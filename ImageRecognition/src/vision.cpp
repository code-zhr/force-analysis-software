#include "vision.h"

#include <opencv2/core/version.hpp>
#include <opencv2/imgproc.hpp>
#if CV_VERSION_MAJOR >= 5
#include <opencv2/geometry.hpp>
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <cctype>
#include <regex>
#include <sstream>
#include <filesystem>
#include <cstdlib>
#include <vector>
#include <QCoreApplication>

#ifdef HAVE_TESSERACT
#include <tesseract/baseapi.h>
#include <tesseract/resultiterator.h>
#endif

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kScale = 2.0;
constexpr double kMergeAngleDegrees = 4.0;
constexpr double kMergePerpendicularDistance = 2.8;
constexpr double kMergeMaximumGap = 8.0;
constexpr double kIntersectionAngleDegrees = 12.0;
constexpr double kIntersectionClusterDistance = 3.5;

struct RawSegment {
    cv::Point2f a;
    cv::Point2f b;
};

double cross(const cv::Point2f &a, const cv::Point2f &b)
{
    return static_cast<double>(a.x) * b.y - static_cast<double>(a.y) * b.x;
}

double dot(const cv::Point2f &a, const cv::Point2f &b)
{
    return static_cast<double>(a.x) * b.x + static_cast<double>(a.y) * b.y;
}

cv::Point2f normalized(const cv::Point2f &v)
{
    const double length = std::hypot(v.x, v.y);
    if (length < 1e-9) {
        return {};
    }
    return cv::Point2f(static_cast<float>(v.x / length),
                       static_cast<float>(v.y / length));
}

double angleDifferenceRadians(double a, double b)
{
    double difference = std::fmod(std::abs(a - b), kPi);
    if (difference < 0.0) {
        difference += kPi;
    }
    return std::min(difference, kPi - difference);
}

double segmentAngle(const RawSegment &segment)
{
    const cv::Point2f direction = segment.b - segment.a;
    double angle = std::atan2(direction.y, direction.x);
    if (angle < 0.0) {
        angle += kPi;
    }
    if (angle >= kPi) {
        angle -= kPi;
    }
    return angle;
}

double pointDistance(const cv::Point2f &a, const cv::Point2f &b)
{
    return std::hypot(static_cast<double>(a.x - b.x),
                      static_cast<double>(a.y - b.y));
}

bool canMerge(const RawSegment &first, const RawSegment &second)
{
    const cv::Point2f firstVector = first.b - first.a;
    const cv::Point2f secondVector = second.b - second.a;
    const double firstLength = pointDistance(first.a, first.b);
    const double secondLength = pointDistance(second.a, second.b);
    if (firstLength < 1.0 || secondLength < 1.0) {
        return false;
    }

    if (angleDifferenceRadians(segmentAngle(first), segmentAngle(second)) >
        kMergeAngleDegrees * kPi / 180.0) {
        return false;
    }

    cv::Point2f u1 = normalized(firstVector);
    cv::Point2f u2 = normalized(secondVector);
    if (dot(u1, u2) < 0.0) {
        u2 *= -1.0F;
    }
    const cv::Point2f direction = normalized(u1 + u2);
    if (pointDistance(direction, cv::Point2f(0.0F, 0.0F)) < 1e-6) {
        return false;
    }
    const cv::Point2f normal(-direction.y, direction.x);
    const cv::Point2f firstMid = (first.a + first.b) * 0.5F;
    const cv::Point2f secondMid = (second.a + second.b) * 0.5F;

    const double perpendicularDistance =
        std::abs(dot(secondMid - firstMid, normal));
    if (perpendicularDistance > kMergePerpendicularDistance) {
        return false;
    }

    const double firstProjectionA = dot(first.a, direction);
    const double firstProjectionB = dot(first.b, direction);
    const double secondProjectionA = dot(second.a, direction);
    const double secondProjectionB = dot(second.b, direction);

    const double firstLow = std::min(firstProjectionA, firstProjectionB);
    const double firstHigh = std::max(firstProjectionA, firstProjectionB);
    const double secondLow = std::min(secondProjectionA, secondProjectionB);
    const double secondHigh = std::max(secondProjectionA, secondProjectionB);
    const double gap = std::max(0.0,
        std::max(firstLow, secondLow) - std::min(firstHigh, secondHigh));

    return gap <= kMergeMaximumGap;
}

RawSegment mergePair(const RawSegment &first, const RawSegment &second)
{
    cv::Point2f u1 = normalized(first.b - first.a);
    cv::Point2f u2 = normalized(second.b - second.a);
    if (dot(u1, u2) < 0.0) {
        u2 *= -1.0F;
    }
    const cv::Point2f direction = normalized(u1 + u2);
    const cv::Point2f normal(-direction.y, direction.x);

    const cv::Point2f points[] = {first.a, first.b, second.a, second.b};
    double minProjection = std::numeric_limits<double>::max();
    double maxProjection = std::numeric_limits<double>::lowest();
    double normalProjectionSum = 0.0;

    for (const auto &point : points) {
        const double along = dot(point, direction);
        minProjection = std::min(minProjection, along);
        maxProjection = std::max(maxProjection, along);
        normalProjectionSum += dot(point, normal);
    }

    const double meanNormal = normalProjectionSum / 4.0;
    const cv::Point2f start = direction * static_cast<float>(minProjection) +
                              normal * static_cast<float>(meanNormal);
    const cv::Point2f end = direction * static_cast<float>(maxProjection) +
                            normal * static_cast<float>(meanNormal);
    return {start, end};
}

std::vector<RawSegment> mergeCollinearSegments(std::vector<RawSegment> segments)
{
    bool changed = true;
    while (changed) {
        changed = false;
        for (std::size_t i = 0; i < segments.size() && !changed; ++i) {
            for (std::size_t j = i + 1; j < segments.size(); ++j) {
                if (!canMerge(segments[i], segments[j])) {
                    continue;
                }
                segments[i] = mergePair(segments[i], segments[j]);
                segments.erase(segments.begin() + static_cast<std::ptrdiff_t>(j));
                changed = true;
                break;
            }
        }
    }
    return segments;
}

std::vector<LineIntersection> findIntersections(
    const std::vector<LineSegment> &lines, const cv::Size &imageSize)
{
    std::vector<LineIntersection> intersections;
    const double minimumSine = std::sin(kIntersectionAngleDegrees * kPi / 180.0);

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const cv::Point2f p = lines[i].start;
        const cv::Point2f r = lines[i].end - lines[i].start;
        const double lengthR = pointDistance(lines[i].start, lines[i].end);
        if (lengthR < 1.0) {
            continue;
        }

        for (std::size_t j = i + 1; j < lines.size(); ++j) {
            const cv::Point2f q = lines[j].start;
            const cv::Point2f s = lines[j].end - lines[j].start;
            const double lengthS = pointDistance(lines[j].start, lines[j].end);
            if (lengthS < 1.0) {
                continue;
            }

            const double denominator = cross(r, s);
            const double sine = std::abs(denominator) / (lengthR * lengthS);
            if (sine < minimumSine) {
                continue;
            }

            const cv::Point2f qMinusP = q - p;
            const double t = cross(qMinusP, s) / denominator;
            const double u = cross(qMinusP, r) / denominator;
            constexpr double endpointTolerance = 0.02;
            if (t < -endpointTolerance || t > 1.0 + endpointTolerance ||
                u < -endpointTolerance || u > 1.0 + endpointTolerance) {
                continue;
            }

            const cv::Point2f point = p + r * static_cast<float>(t);
            if (point.x < 0.0F || point.y < 0.0F ||
                point.x >= static_cast<float>(imageSize.width) ||
                point.y >= static_cast<float>(imageSize.height)) {
                continue;
            }

            bool mergedIntoExisting = false;
            for (auto &existing : intersections) {
                if (pointDistance(existing.point, point) <=
                    kIntersectionClusterDistance) {
                    const float count = static_cast<float>(existing.lineIndices.size());
                    existing.point = (existing.point * count + point) / (count + 1.0F);
                    if (std::find(existing.lineIndices.begin(), existing.lineIndices.end(),
                                  static_cast<int>(i)) == existing.lineIndices.end()) {
                        existing.lineIndices.push_back(static_cast<int>(i));
                    }
                    if (std::find(existing.lineIndices.begin(), existing.lineIndices.end(),
                                  static_cast<int>(j)) == existing.lineIndices.end()) {
                        existing.lineIndices.push_back(static_cast<int>(j));
                    }
                    mergedIntoExisting = true;
                    break;
                }
            }

            if (!mergedIntoExisting) {
                intersections.push_back({point,
                    {static_cast<int>(i), static_cast<int>(j)}});
            }
        }
    }

    return intersections;
}

cv::Mat toGray(const cv::Mat &image)
{
    if (image.empty()) {
        return {};
    }
    cv::Mat gray;
    if (image.channels() == 1) {
        gray = image.clone();
    } else if (image.channels() == 4) {
        cv::cvtColor(image, gray, cv::COLOR_BGRA2GRAY);
    } else {
        cv::cvtColor(image, gray, cv::COLOR_BGR2GRAY);
    }
    return gray;
}

} // namespace

cv::Mat makeBinaryPreview(const cv::Mat &image)
{
    cv::Mat gray = toGray(image);
    if (gray.empty()) {
        return {};
    }

    cv::Mat softened;
    cv::GaussianBlur(gray, softened, cv::Size(3, 3), 0.0);

    cv::Mat binary;
    int blockSize = 21;
    if (std::min(gray.cols, gray.rows) < 35) {
        blockSize = 11;
    }
    cv::adaptiveThreshold(softened, binary, 255,
                          cv::ADAPTIVE_THRESH_GAUSSIAN_C,
                          cv::THRESH_BINARY_INV,
                          blockSize, 8.0);
    return binary;
}

DetectionResult detectStructureLines(const cv::Mat &image)
{
    DetectionResult result;
    if (image.empty()) {
        return result;
    }

    result.gray = toGray(image);
    result.binary = makeBinaryPreview(image);

    cv::Mat enlarged;
    cv::resize(result.gray, enlarged, cv::Size(), kScale, kScale,
               cv::INTER_CUBIC);

    cv::Mat softened;
    cv::GaussianBlur(enlarged, softened, cv::Size(3, 3), 0.0);
    cv::Canny(softened, result.edges, 35.0, 110.0);

    std::vector<cv::Vec4i> houghLines;
    const int houghThreshold = 36;
    const int minimumLineLength = std::max(20, static_cast<int>(image.cols * 0.07));
    const int maximumLineGap = std::max(8, static_cast<int>(image.cols * 0.036));
    cv::HoughLinesP(result.edges, houghLines, 1.0, CV_PI / 180.0,
                    houghThreshold, minimumLineLength, maximumLineGap);
    result.rawSegmentCount = static_cast<int>(houghLines.size());

    std::vector<RawSegment> rawSegments;
    rawSegments.reserve(houghLines.size());
    for (const auto &line : houghLines) {
        rawSegments.push_back({
            cv::Point2f(static_cast<float>(line[0] / kScale),
                        static_cast<float>(line[1] / kScale)),
            cv::Point2f(static_cast<float>(line[2] / kScale),
                        static_cast<float>(line[3] / kScale))
        });
    }

    const auto merged = mergeCollinearSegments(std::move(rawSegments));
    result.lines.reserve(merged.size());
    for (const auto &segment : merged) {
        const double length = pointDistance(segment.a, segment.b);
        if (length < 5.0) {
            continue;
        }
        const double angle = std::atan2(segment.b.y - segment.a.y,
                                        segment.b.x - segment.a.x) * 180.0 / kPi;
        result.lines.push_back({segment.a, segment.b, length, angle});
    }

    result.intersections = findIntersections(result.lines, image.size());

    if (image.channels() == 1) {
        cv::cvtColor(image, result.annotated, cv::COLOR_GRAY2BGR);
    } else if (image.channels() == 4) {
        cv::cvtColor(image, result.annotated, cv::COLOR_BGRA2BGR);
    } else {
        result.annotated = image.clone();
    }

    for (std::size_t i = 0; i < result.lines.size(); ++i) {
        const auto &line = result.lines[i];
        cv::line(result.annotated, line.start, line.end,
                 cv::Scalar(35, 190, 45), 1, cv::LINE_AA);
        cv::circle(result.annotated, line.start, 2,
                   cv::Scalar(0, 220, 255), cv::FILLED, cv::LINE_AA);
        cv::circle(result.annotated, line.end, 2,
                   cv::Scalar(0, 220, 255), cv::FILLED, cv::LINE_AA);
    }

    for (std::size_t i = 0; i < result.intersections.size(); ++i) {
        cv::circle(result.annotated, result.intersections[i].point, 3,
                   cv::Scalar(0, 0, 255), cv::FILLED, cv::LINE_AA);
    }

    return result;
}

namespace {

struct SupportPattern {
    std::vector<std::pair<int, int>> clusters; // absolute x start/end
    double coverage = 0.0;
};

bool hasInkNear(const cv::Mat &binary, int x, int y)
{
    for (int dy = -1; dy <= 1; ++dy) {
        const int yy = y + dy;
        if (yy < 0 || yy >= binary.rows) {
            continue;
        }
        for (int dx = -2; dx <= 2; ++dx) {
            const int xx = x + dx;
            if (xx >= 0 && xx < binary.cols && binary.at<uchar>(yy, xx) > 0) {
                return true;
            }
        }
    }
    return false;
}

SupportPattern findSupportPatterns(const cv::Mat &binary,
                                   int xStart, int xEnd, double beamY)
{
    SupportPattern result;
    const int y = cvRound(beamY);
    const int firstX = std::max(0, xStart);
    const int lastX = std::min(binary.cols - 1, xEnd);
    if (firstX >= lastX || y < 0 || y >= binary.rows) {
        return result;
    }

    std::vector<unsigned char> matched;
    matched.reserve(static_cast<std::size_t>(lastX - firstX + 1));

    for (int centerX = firstX; centerX <= lastX; ++centerX) {
        int leftHits = 0;
        int rightHits = 0;
        int validSteps = 0;

        for (int dy = 4; dy < 26 && y + dy + 1 < binary.rows; ++dy) {
            ++validSteps;
            const int dx = cvRound(0.58 * dy);
            if (hasInkNear(binary, centerX - dx, y + dy)) {
                ++leftHits;
            }
            if (hasInkNear(binary, centerX + dx, y + dy)) {
                ++rightHits;
            }
        }

        const double score = validSteps > 0
            ? static_cast<double>(std::min(leftHits, rightHits)) / validSteps
            : 0.0;
        matched.push_back(score > 0.45 ? 1U : 0U);
    }

    int matchedCount = 0;
    for (const auto value : matched) {
        matchedCount += value != 0U ? 1 : 0;
    }
    result.coverage = matched.empty()
        ? 0.0
        : static_cast<double>(matchedCount) / matched.size();

    int runStart = -1;
    int lastMatched = -1;
    for (int i = 0; i < static_cast<int>(matched.size()); ++i) {
        if (matched[static_cast<std::size_t>(i)] != 0U) {
            if (runStart < 0) {
                runStart = i;
            }
            lastMatched = i;
            continue;
        }

        // Small gaps are allowed because scanned support edges may be broken
        // by antialiasing or the beam's own stroke.
        if (runStart >= 0 && i - lastMatched > 4) {
            const int width = lastMatched - runStart + 1;
            if (width >= 2 && width <= 30) {
                result.clusters.emplace_back(firstX + runStart,
                                             firstX + lastMatched);
            }
            runStart = -1;
            lastMatched = -1;
        }
    }
    if (runStart >= 0) {
        const int width = lastMatched - runStart + 1;
        if (width >= 2 && width <= 30) {
            result.clusters.emplace_back(firstX + runStart,
                                         firstX + lastMatched);
        }
    }

    return result;
}

bool hasFixedEndBoundary(const cv::Mat &binary, int xStart, double beamY)
{
    const int kernelHeight = std::max(10, cvRound(binary.rows * 0.12));
    const cv::Mat verticalKernel = cv::getStructuringElement(
        cv::MORPH_RECT, cv::Size(1, kernelHeight));
    cv::Mat verticalMask;
    cv::morphologyEx(binary, verticalMask, cv::MORPH_OPEN, verticalKernel);

    cv::Mat labels;
    cv::Mat stats;
    cv::Mat centroids;
    const int count = cv::connectedComponentsWithStats(
        verticalMask, labels, stats, centroids, 8, CV_32S);
    const int verticalMargin = std::max(8, cvRound(binary.rows * 0.10));

    for (int i = 1; i < count; ++i) {
        const int x = stats.at<int>(i, cv::CC_STAT_LEFT);
        const int y = stats.at<int>(i, cv::CC_STAT_TOP);
        const int width = stats.at<int>(i, cv::CC_STAT_WIDTH);
        const int height = stats.at<int>(i, cv::CC_STAT_HEIGHT);
        if (width > 8 || height < binary.rows * 0.12) {
            continue;
        }
        if (std::abs(x - xStart) > 10) {
            continue;
        }
        if (y > beamY - verticalMargin ||
            y + height < beamY + verticalMargin) {
            continue;
        }
        return true;
    }
    return false;
}

int countSupportHorizontalBars(const cv::Mat &binary, int centerX, double beamY)
{
    // Pin supports normally have one base line below the triangular body.
    // Roller supports usually show two separate horizontal lines: the roller
    // carrier and the ground/base line. This cue is intentionally local.
    const int halfWidth = std::max(10, cvRound(binary.cols * 0.045));
    const int yStart = cvRound(beamY) + 6;
    const int yEnd = std::min(binary.rows, cvRound(beamY) +
                              std::max(26, cvRound(binary.rows * 0.22)));
    const int xStart = std::max(0, centerX - halfWidth);
    const int xEnd = std::min(binary.cols, centerX + halfWidth + 1);
    if (xEnd - xStart < 8 || yEnd - yStart < 5) {
        return 0;
    }

    const cv::Mat roi = binary(cv::Rect(xStart, yStart,
                                        xEnd - xStart, yEnd - yStart));
    const int kernelWidth = std::max(6, cvRound(binary.cols * 0.025));
    const cv::Mat horizontalKernel = cv::getStructuringElement(
        cv::MORPH_RECT, cv::Size(kernelWidth, 1));
    cv::Mat horizontal;
    cv::morphologyEx(roi, horizontal, cv::MORPH_OPEN, horizontalKernel);

    std::vector<int> activeRows;
    for (int y = 0; y < horizontal.rows; ++y) {
        const int count = cv::countNonZero(horizontal.row(y));
        if (count >= kernelWidth) {
            activeRows.push_back(y);
        }
    }

    int clusters = 0;
    int previous = -10;
    for (const int row : activeRows) {
        if (row > previous + 1) {
            ++clusters;
        }
        previous = row;
    }
    return clusters;
}

SupportCandidate classifySupportCandidate(const cv::Mat &binary,
                                          const cv::Point2f &point,
                                          bool triangularCue,
                                          bool fixedBoundaryCue)
{
    SupportCandidate candidate;
    candidate.point = point;
    candidate.triangularCue = triangularCue;
    candidate.fixedBoundaryCue = fixedBoundaryCue;

    if (fixedBoundaryCue) {
        candidate.type = SupportType::Fixed;
        candidate.confidence = 0.90;
        return candidate;
    }

    candidate.horizontalLineClusterCount = countSupportHorizontalBars(
        binary, cvRound(point.x), point.y);

    if (triangularCue && candidate.horizontalLineClusterCount >= 2) {
        candidate.type = SupportType::Roller;
        candidate.confidence = candidate.horizontalLineClusterCount >= 3 ? 0.88 : 0.84;
    } else if (triangularCue && candidate.horizontalLineClusterCount == 1) {
        candidate.type = SupportType::Pinned;
        candidate.confidence = 0.78;
    } else {
        candidate.type = SupportType::Unknown;
        candidate.confidence = 0.35;
    }
    return candidate;
}

cv::Scalar supportColor(SupportType type)
{
    switch (type) {
    case SupportType::Pinned: return cv::Scalar(0, 180, 0);       // green
    case SupportType::Roller: return cv::Scalar(255, 150, 0);    // blue/cyan
    case SupportType::Fixed: return cv::Scalar(0, 130, 255);      // orange
    case SupportType::Unknown: return cv::Scalar(0, 220, 255);   // yellow
    }
    return cv::Scalar(0, 220, 255);
}

const char *supportShortLabel(SupportType type)
{
    switch (type) {
    case SupportType::Pinned: return "P";
    case SupportType::Roller: return "R";
    case SupportType::Fixed: return "F";
    case SupportType::Unknown: return "?";
    }
    return "?";
}

void addOrMergeNode(std::vector<StructuralNode> &nodes,
                    const cv::Point2f &point,
                    bool endpoint, bool support, double tolerance)
{
    for (auto &node : nodes) {
        const double distance = std::hypot(
            static_cast<double>(node.point.x - point.x),
            static_cast<double>(node.point.y - point.y));
        if (distance <= tolerance) {
            node.isBeamEndpoint = node.isBeamEndpoint || endpoint;
            node.isSupportCandidate = node.isSupportCandidate || support;
            node.point = (node.point + point) * 0.5F;
            return;
        }
    }
    nodes.push_back({point, endpoint, support});
}

cv::Mat toBgrImage(const cv::Mat &image)
{
    cv::Mat output;
    if (image.channels() == 1) {
        cv::cvtColor(image, output, cv::COLOR_GRAY2BGR);
    } else if (image.channels() == 4) {
        cv::cvtColor(image, output, cv::COLOR_BGRA2BGR);
    } else {
        output = image.clone();
    }
    return output;
}

} // namespace

StructureAnalysis analyzeMainBeam(const cv::Mat &image)
{
    StructureAnalysis result;
    if (image.empty()) {
        return result;
    }

    const cv::Mat binary = makeBinaryPreview(image);
    if (binary.empty()) {
        return result;
    }

    const int horizontalKernelWidth = std::max(12, cvRound(image.cols * 0.10));
    const int closingKernelWidth = std::max(3, cvRound(image.cols * 0.025));
    const cv::Mat horizontalKernel = cv::getStructuringElement(
        cv::MORPH_RECT, cv::Size(horizontalKernelWidth, 1));
    const cv::Mat closingKernel = cv::getStructuringElement(
        cv::MORPH_RECT, cv::Size(closingKernelWidth, 1));

    cv::Mat horizontalMask;
    cv::morphologyEx(binary, horizontalMask, cv::MORPH_OPEN, horizontalKernel);
    cv::morphologyEx(horizontalMask, horizontalMask, cv::MORPH_CLOSE, closingKernel);

    cv::Mat labels;
    cv::Mat stats;
    cv::Mat centroids;
    const int componentCount = cv::connectedComponentsWithStats(
        horizontalMask, labels, stats, centroids, 8, CV_32S);

    const double minimumWidth = image.cols * 0.25;
    const double maximumHeight = std::max(10.0, image.rows * 0.08);
    for (int i = 1; i < componentCount; ++i) {
        const int x = stats.at<int>(i, cv::CC_STAT_LEFT);
        const int y = stats.at<int>(i, cv::CC_STAT_TOP);
        const int width = stats.at<int>(i, cv::CC_STAT_WIDTH);
        const int height = stats.at<int>(i, cv::CC_STAT_HEIGHT);
        if (width < minimumWidth || height > maximumHeight) {
            continue;
        }

        const double beamY = y + (height - 1) * 0.5;
        const int xEnd = x + width - 1;
        const SupportPattern support = findSupportPatterns(binary, x, xEnd, beamY);
        const bool fixedEnd = hasFixedEndBoundary(binary, x, beamY);
        const double centerScore = std::max(0.0, 1.0 -
            std::abs(beamY - image.rows * 0.5) / (image.rows * 0.5));
        const double lengthScore = static_cast<double>(width) / image.cols;

        double supportBonus = 0.0;
        if (support.coverage <= 0.30) {
            if (support.clusters.size() >= 2) {
                supportBonus = 0.22;
            } else if (support.clusters.size() == 1) {
                supportBonus = 0.10;
            }
        }
        const double fixedEndBonus = fixedEnd ? 0.28 : 0.0;
        const double distributedArrowPenalty = support.coverage > 0.30 ? 0.35 : 0.0;
        const double score = 0.45 * lengthScore + 0.35 * centerScore +
                             supportBonus + fixedEndBonus - distributedArrowPenalty;

        HorizontalCandidate candidate;
        candidate.start = cv::Point2f(static_cast<float>(x),
                                      static_cast<float>(beamY));
        candidate.end = cv::Point2f(static_cast<float>(xEnd),
                                    static_cast<float>(beamY));
        candidate.score = score;
        candidate.supportCoverage = support.coverage;
        candidate.supportClusterCount = support.coverage <= 0.30
            ? static_cast<int>(support.clusters.size()) : 0;
        candidate.fixedEndCue = fixedEnd;
        result.horizontalCandidates.push_back(candidate);

        if (score > result.beamScore) {
            result.beamScore = score;
            result.beamStart = candidate.start;
            result.beamEnd = candidate.end;
            result.supportCoverage = support.coverage;
            result.fixedEndCandidate = fixedEnd;
            result.supportCandidates.clear();
            if (support.coverage <= 0.30) {
                for (const auto &cluster : support.clusters) {
                    const float centerX = (cluster.first + cluster.second) * 0.5F;
                    const cv::Point2f supportPoint(centerX, static_cast<float>(beamY));
                    result.supportCandidates.push_back(classifySupportCandidate(
                        binary, supportPoint, true, false));
                }
            }
            if (fixedEnd) {
                const cv::Point2f fixedPoint(static_cast<float>(x),
                                             static_cast<float>(beamY));
                result.supportCandidates.push_back(classifySupportCandidate(
                    binary, fixedPoint, false, true));
            }
        }
    }

    std::sort(result.horizontalCandidates.begin(), result.horizontalCandidates.end(),
        [](const HorizontalCandidate &a, const HorizontalCandidate &b) {
            return a.score > b.score;
        });

    result.beamFound = result.beamScore >= 0.58;
    result.annotated = toBgrImage(image);
    if (!result.beamFound) {
        cv::putText(result.annotated, "No reliable beam candidate",
                    cv::Point(8, std::max(18, image.rows - 8)),
                    cv::FONT_HERSHEY_SIMPLEX, 0.42,
                    cv::Scalar(0, 0, 220), 1, cv::LINE_AA);
        return result;
    }

    const double beamLength = std::hypot(
        static_cast<double>(result.beamEnd.x - result.beamStart.x),
        static_cast<double>(result.beamEnd.y - result.beamStart.y));
    const double nodeTolerance = std::max(4.0, beamLength * 0.025);
    addOrMergeNode(result.nodes, result.beamStart, true, false, nodeTolerance);
    addOrMergeNode(result.nodes, result.beamEnd, true, false, nodeTolerance);
    for (const auto &support : result.supportCandidates) {
        addOrMergeNode(result.nodes, support.point, false, true, nodeTolerance);
    }

    // V0.4: retain V0.3 endpoint/support-node ordering along the selected beam axis,
    // then create member candidates between adjacent nodes.
    std::sort(result.nodes.begin(), result.nodes.end(),
        [](const StructuralNode &a, const StructuralNode &b) {
            if (a.point.x != b.point.x) {
                return a.point.x < b.point.x;
            }
            return a.point.y < b.point.y;
        });

    for (std::size_t i = 0; i + 1 < result.nodes.size(); ++i) {
        const double segmentLength = pointDistance(
            result.nodes[i].point, result.nodes[i + 1].point);
        if (segmentLength >= nodeTolerance) {
            result.members.push_back({static_cast<int>(i),
                                      static_cast<int>(i + 1)});
        }
    }

    cv::line(result.annotated, result.beamStart, result.beamEnd,
             cv::Scalar(255, 0, 255), 3, cv::LINE_AA);

    // Draw member IDs near the beam axis and node IDs beside each node.
    for (std::size_t i = 0; i < result.members.size(); ++i) {
        const auto &member = result.members[i];
        const cv::Point2f midpoint =
            (result.nodes[static_cast<std::size_t>(member.startNodeIndex)].point +
             result.nodes[static_cast<std::size_t>(member.endNodeIndex)].point) * 0.5F;
        const cv::Point textPoint(cvRound(midpoint.x - 7.0F),
                                  std::max(12, cvRound(midpoint.y - 9.0F)));
        cv::putText(result.annotated, "M" + std::to_string(i + 1), textPoint,
                    cv::FONT_HERSHEY_SIMPLEX, 0.32,
                    cv::Scalar(0, 0, 0), 3, cv::LINE_AA);
        cv::putText(result.annotated, "M" + std::to_string(i + 1), textPoint,
                    cv::FONT_HERSHEY_SIMPLEX, 0.32,
                    cv::Scalar(0, 220, 255), 1, cv::LINE_AA);
    }

    for (std::size_t i = 0; i < result.nodes.size(); ++i) {
        const auto &node = result.nodes[i];
        const cv::Scalar color = node.isSupportCandidate
            ? cv::Scalar(255, 190, 0) : cv::Scalar(0, 0, 255);
        cv::circle(result.annotated, node.point, 4, color,
                   cv::FILLED, cv::LINE_AA);
        const cv::Point labelPoint(cvRound(node.point.x + 5.0F),
                                   std::max(10, cvRound(node.point.y - 5.0F)));
        const std::string nodeLabel = "N" + std::to_string(i + 1);
        cv::putText(result.annotated, nodeLabel, labelPoint,
                    cv::FONT_HERSHEY_SIMPLEX, 0.30,
                    cv::Scalar(0, 0, 0), 3, cv::LINE_AA);
        cv::putText(result.annotated, nodeLabel, labelPoint,
                    cv::FONT_HERSHEY_SIMPLEX, 0.30,
                    cv::Scalar(255, 255, 255), 1, cv::LINE_AA);
    }

    for (const auto &support : result.supportCandidates) {
        const cv::Scalar color = supportColor(support.type);
        cv::circle(result.annotated, support.point, 7, color, 2, cv::LINE_AA);
        const cv::Point labelPoint(cvRound(support.point.x + 7.0F),
                                   std::min(image.rows - 3,
                                            cvRound(support.point.y + 15.0F)));
        cv::putText(result.annotated, supportShortLabel(support.type), labelPoint,
                    cv::FONT_HERSHEY_SIMPLEX, 0.38,
                    cv::Scalar(0, 0, 0), 3, cv::LINE_AA);
        cv::putText(result.annotated, supportShortLabel(support.type), labelPoint,
                    cv::FONT_HERSHEY_SIMPLEX, 0.38,
                    color, 1, cv::LINE_AA);
    }
    return result;
}

namespace {

struct LoadArrowCluster {
    double centerX = 0.0;
    int topY = 0;
    int bottomY = 0;
    int strength = 0;
};

struct HorizontalLoadBlob {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    double leftTipScore = 0.0;
    double rightTipScore = 0.0;
};

std::vector<HorizontalLoadBlob> findHorizontalLoadBlobs(
    const cv::Mat &binary, int minimumWidth)
{
    std::vector<HorizontalLoadBlob> blobs;
    if (binary.empty()) return blobs;

    const int kernelWidth = std::max(4, minimumWidth / 2);
    const cv::Mat kernel = cv::getStructuringElement(
        cv::MORPH_RECT, cv::Size(kernelWidth, 1));
    cv::Mat horizontalMask;
    cv::morphologyEx(binary, horizontalMask, cv::MORPH_OPEN, kernel);

    cv::Mat labels, stats, centroids;
    const int count = cv::connectedComponentsWithStats(
        horizontalMask, labels, stats, centroids, 8, CV_32S);

    for (int label = 1; label < count; ++label) {
        const int x = stats.at<int>(label, cv::CC_STAT_LEFT);
        const int y = stats.at<int>(label, cv::CC_STAT_TOP);
        const int width = stats.at<int>(label, cv::CC_STAT_WIDTH);
        const int height = stats.at<int>(label, cv::CC_STAT_HEIGHT);
        if (width < minimumWidth || height > 24) continue;

        std::vector<double> columns(static_cast<std::size_t>(width), 0.0);
        for (int column = 0; column < width; ++column) {
            int pixels = 0;
            for (int row = 0; row < height; ++row) {
                if (labels.at<int>(y + row, x + column) == label) ++pixels;
            }
            columns[static_cast<std::size_t>(column)] = pixels;
        }

        const int edgeWindow = std::min(2, width / 3);
        const int innerWindow = std::min(5, std::max(2, width / 3));
        double leftEdge = 0.0, leftInner = 0.0;
        double rightEdge = 0.0, rightInner = 0.0;
        for (int i = 0; i < edgeWindow; ++i) {
            leftEdge += columns[static_cast<std::size_t>(i)];
            rightEdge += columns[static_cast<std::size_t>(width - 1 - i)];
        }
        for (int i = edgeWindow; i < edgeWindow + innerWindow; ++i) {
            leftInner += columns[static_cast<std::size_t>(i)];
            rightInner += columns[static_cast<std::size_t>(width - 1 - i)];
        }
        leftEdge /= std::max(1, edgeWindow);
        rightEdge /= std::max(1, edgeWindow);
        leftInner /= std::max(1, innerWindow);
        rightInner /= std::max(1, innerWindow);

        blobs.push_back({x, y, width, height,
                         leftInner - leftEdge, rightInner - rightEdge});
    }
    return blobs;
}

int inferArrowArmDirection(const HorizontalLoadBlob &blob,
                           double stemX, double beamLength)
{
    const double leftDistance = stemX - blob.x;
    const double rightDistance = blob.x + blob.width - 1.0 - stemX;
    int direction = 0;
    double tipScore = 0.0;

    if (leftDistance <= 4.0 && rightDistance > 4.0) {
        direction = 1;
        tipScore = std::abs(blob.rightTipScore);
    } else if (rightDistance <= 4.0 && leftDistance > 4.0) {
        direction = -1;
        tipScore = std::abs(blob.leftTipScore);
    } else {
        const double leftScore = std::abs(blob.leftTipScore);
        const double rightScore = std::abs(blob.rightTipScore);
        if (std::abs(leftScore - rightScore) < 0.35) return 0;
        direction = leftScore > rightScore ? -1 : 1;
        tipScore = std::max(leftScore, rightScore);
    }

    // Long components may include unrelated load caps/dimension strokes.
    const double requiredScore = blob.width > beamLength * 0.25 ? 0.80 : 0.28;
    return tipScore >= requiredScore ? direction : 0;
}

double medianValue(std::vector<double> values)
{
    if (values.empty()) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    const std::size_t middle = values.size() / 2;
    if (values.size() % 2 == 0) {
        return (values[middle - 1] + values[middle]) * 0.5;
    }
    return values[middle];
}

std::vector<LoadArrowCluster> verticalClusters(const cv::Mat &verticalMask,
                                                int xOffset,
                                                int yOffset,
                                                int minimumProjection,
                                                int maximumWidth)
{
    std::vector<LoadArrowCluster> clusters;
    if (verticalMask.empty()) {
        return clusters;
    }

    std::vector<int> projection(static_cast<std::size_t>(verticalMask.cols), 0);
    for (int x = 0; x < verticalMask.cols; ++x) {
        projection[static_cast<std::size_t>(x)] =
            cv::countNonZero(verticalMask.col(x));
    }

    int x = 0;
    while (x < verticalMask.cols) {
        if (projection[static_cast<std::size_t>(x)] < minimumProjection) {
            ++x;
            continue;
        }

        const int first = x;
        int strength = projection[static_cast<std::size_t>(x)];
        while (x < verticalMask.cols &&
               projection[static_cast<std::size_t>(x)] >= minimumProjection) {
            strength = std::max(strength, projection[static_cast<std::size_t>(x)]);
            ++x;
        }
        const int last = x - 1;
        const int width = last - first + 1;
        if (width > 0 && width <= maximumWidth) {
            int top = verticalMask.rows;
            int bottom = -1;
            for (int cx = first; cx <= last; ++cx) {
                for (int cy = 0; cy < verticalMask.rows; ++cy) {
                    if (verticalMask.at<uchar>(cy, cx) > 0) {
                        top = std::min(top, cy);
                        bottom = std::max(bottom, cy);
                    }
                }
            }
            if (bottom >= top) {
                clusters.push_back({
                    xOffset + (first + last) * 0.5,
                    yOffset + top,
                    yOffset + bottom,
                    strength
                });
            }
        }
    }
    return clusters;
}

bool isNearSupport(const cv::Point2f &point,
                   const StructureAnalysis &structure,
                   double tolerance)
{
    for (const auto &support : structure.supportCandidates) {
        if (pointDistance(point, support.point) <= tolerance) {
            return true;
        }
    }
    return false;
}

std::vector<int> findOverlappingMembers(const StructureAnalysis &structure,
                                        double xStart,
                                        double xEnd)
{
    std::vector<int> result;
    for (std::size_t i = 0; i < structure.members.size(); ++i) {
        const auto &member = structure.members[i];
        if (member.startNodeIndex < 0 || member.endNodeIndex < 0 ||
            member.startNodeIndex >= static_cast<int>(structure.nodes.size()) ||
            member.endNodeIndex >= static_cast<int>(structure.nodes.size())) {
            continue;
        }
        const double memberStart = std::min(
            structure.nodes[static_cast<std::size_t>(member.startNodeIndex)].point.x,
            structure.nodes[static_cast<std::size_t>(member.endNodeIndex)].point.x);
        const double memberEnd = std::max(
            structure.nodes[static_cast<std::size_t>(member.startNodeIndex)].point.x,
            structure.nodes[static_cast<std::size_t>(member.endNodeIndex)].point.x);
        if (std::max(memberStart, xStart) <= std::min(memberEnd, xEnd) + 2.0) {
            result.push_back(static_cast<int>(i));
        }
    }
    return result;
}

void drawLoadLabel(cv::Mat &image, const std::string &label,
                   const cv::Point &anchor, const cv::Scalar &color)
{
    const int y = std::max(12, std::min(image.rows - 4, anchor.y));
    cv::putText(image, label, cv::Point(anchor.x, y),
                cv::FONT_HERSHEY_SIMPLEX, 0.38,
                cv::Scalar(0, 0, 0), 3, cv::LINE_AA);
    cv::putText(image, label, cv::Point(anchor.x, y),
                cv::FONT_HERSHEY_SIMPLEX, 0.38,
                color, 1, cv::LINE_AA);
}

} // namespace

LoadAnalysis analyzeLoads(const cv::Mat &image,
                          const StructureAnalysis &structure)
{
    LoadAnalysis result;
    if (image.empty()) {
        return result;
    }

    result.annotated = structure.annotated.empty()
        ? toBgrImage(image) : structure.annotated.clone();
    if (!structure.beamFound) {
        return result;
    }

    const cv::Mat binary = makeBinaryPreview(image);
    if (binary.empty()) {
        return result;
    }

    const double beamYValue =
        (static_cast<double>(structure.beamStart.y) + structure.beamEnd.y) * 0.5;
    const int beamY = cvRound(beamYValue);
    const int beamXStart = std::max(0, cvRound(std::min(
        structure.beamStart.x, structure.beamEnd.x)));
    const int beamXEnd = std::min(binary.cols - 1, cvRound(std::max(
        structure.beamStart.x, structure.beamEnd.x)));
    const double beamLength = std::max(1.0,
        static_cast<double>(beamXEnd - beamXStart));
    if (beamXEnd - beamXStart < 20 || beamY < 8 || beamY >= binary.rows) {
        return result;
    }
    result.beamFound = true;

    // Part 1: find a horizontal load cap above the beam, then count repeated
    // vertical strokes below it. Repeated, near-periodic strokes are treated
    // as a distributed-load candidate, not as a confirmed physical load.
    const int horizontalKernelWidth = std::max(
        8, cvRound(beamLength * 0.14));
    const cv::Mat horizontalKernel = cv::getStructuringElement(
        cv::MORPH_RECT, cv::Size(horizontalKernelWidth, 1));
    cv::Mat horizontalMask;
    cv::morphologyEx(binary, horizontalMask, cv::MORPH_OPEN, horizontalKernel);

    cv::Mat labels;
    cv::Mat stats;
    cv::Mat centroids;
    const int componentCount = cv::connectedComponentsWithStats(
        horizontalMask, labels, stats, centroids, 8, CV_32S);

    std::vector<std::pair<double, double>> distributedRanges;
    for (int component = 1; component < componentCount; ++component) {
        const int x = stats.at<int>(component, cv::CC_STAT_LEFT);
        const int y = stats.at<int>(component, cv::CC_STAT_TOP);
        const int width = stats.at<int>(component, cv::CC_STAT_WIDTH);
        const int height = stats.at<int>(component, cv::CC_STAT_HEIGHT);
        if (width < beamLength * 0.14 || y >= beamY - 6 ||
            y < std::max(0, beamY - cvRound(std::max(
                binary.rows * 0.55, beamLength * 0.50)))) {
            continue;
        }
        if (x + width < beamXStart || x > beamXEnd) {
            continue;
        }

        const int roiTop = std::min(beamY - 2, y + std::max(1, height));
        const int roiHeight = beamY - 2 - roiTop;
        if (roiHeight < 5) {
            continue;
        }

        const cv::Rect roiRect(std::max(0, x), roiTop,
            std::min(binary.cols, x + width) - std::max(0, x), roiHeight);
        if (roiRect.width < 8 || roiRect.height < 5) {
            continue;
        }

        const cv::Mat roi = binary(roiRect);
        const int verticalKernelHeight = std::max(
            3, std::min(8, cvRound((beamY - y) * 0.12)));
        const cv::Mat verticalKernel = cv::getStructuringElement(
            cv::MORPH_RECT, cv::Size(1, verticalKernelHeight));
        cv::Mat verticalMask;
        cv::morphologyEx(roi, verticalMask, cv::MORPH_OPEN, verticalKernel);

        const int minimumProjection = std::max(
            3, cvRound((beamY - y) * 0.12));
        const auto arrows = verticalClusters(
            verticalMask, roiRect.x, roiRect.y, minimumProjection, 6);
        if (arrows.size() < 4) {
            continue;
        }

        std::vector<double> centers;
        centers.reserve(arrows.size());
        for (const auto &arrow : arrows) {
            centers.push_back(arrow.centerX);
        }
        std::sort(centers.begin(), centers.end());
        std::vector<double> gaps;
        for (std::size_t i = 1; i < centers.size(); ++i) {
            gaps.push_back(centers[i] - centers[i - 1]);
        }
        const double medianGap = medianValue(gaps);
        if (medianGap < 3.0 || medianGap > 30.0 ||
            centers.back() - centers.front() < beamLength * 0.15) {
            continue;
        }

        double squaredDeviation = 0.0;
        for (const double gap : gaps) {
            const double deviation = gap - medianGap;
            squaredDeviation += deviation * deviation;
        }
        const double gapVariation = gaps.empty() ? 1.0 :
            std::sqrt(squaredDeviation / gaps.size()) / medianGap;
        if (gapVariation > 0.65) {
            continue;
        }

        LoadCandidate candidate;
        candidate.kind = LoadKind::Distributed;
        candidate.direction = LoadDirection::Down;
        candidate.startPoint = cv::Point2f(
            static_cast<float>(centers.front()), static_cast<float>(y + height * 0.5));
        candidate.endPoint = cv::Point2f(
            static_cast<float>(centers.back()), static_cast<float>(y + height * 0.5));
        candidate.applicationPoint = cv::Point2f(
            (candidate.startPoint.x + candidate.endPoint.x) * 0.5F,
            static_cast<float>(beamY));
        candidate.arrowCount = static_cast<int>(arrows.size());
        candidate.confidence = std::max(0.55, std::min(
            0.94, 0.72 + 0.015 * (static_cast<double>(arrows.size()) - 4.0) -
            0.12 * gapVariation));
        candidate.needsReview = true;
        candidate.memberIndices = findOverlappingMembers(
            structure, centers.front(), centers.back());
        for (const double center : centers) {
            candidate.arrowCenters.emplace_back(
                static_cast<float>(center), static_cast<float>(beamY));
        }

        distributedRanges.emplace_back(centers.front(), centers.back());
        result.candidates.push_back(std::move(candidate));
    }

    // Part 2: find long vertical strokes that meet the beam. A stroke close
    // to a support or inside a detected distributed-load range is excluded.
    // Endpoint candidates require a visible widening near the beam so a
    // moment-symbol stem is less likely to be mistaken for a vertical force.
    const int verticalKernelHeight = std::max(
        4, cvRound(binary.rows * 0.035));
    const cv::Mat pointKernel = cv::getStructuringElement(
        cv::MORPH_RECT, cv::Size(1, verticalKernelHeight));
    const cv::Rect upperBeamRect(
        beamXStart, 0, beamXEnd - beamXStart + 1, std::max(1, beamY - 2));
    cv::Mat pointVerticalMask;
    cv::morphologyEx(binary(upperBeamRect), pointVerticalMask,
                     cv::MORPH_OPEN, pointKernel);
    const auto pointStrokes = verticalClusters(
        pointVerticalMask, beamXStart, 0,
        std::max(5, cvRound(binary.rows * 0.04)), 8);

    for (const auto &stroke : pointStrokes) {
        const double x = stroke.centerX;
        const double strokeHeight = stroke.bottomY - stroke.topY + 1.0;
        if (stroke.bottomY < beamY - 5 ||
            strokeHeight < std::max(12.0, beamLength * 0.15)) {
            continue;
        }

        const cv::Point2f applicationPoint(
            static_cast<float>(x), static_cast<float>(beamY));
        if (isNearSupport(applicationPoint, structure,
                          std::max(7.0, beamLength * 0.04))) {
            continue;
        }

        bool insideDistributedRange = false;
        for (const auto &range : distributedRanges) {
            if (x >= range.first - 5.0 && x <= range.second + 5.0) {
                insideDistributedRange = true;
                break;
            }
        }
        if (insideDistributedRange) {
            continue;
        }

        const double endpointTolerance = std::max(6.0, beamLength * 0.04);
        const bool nearBeamEndpoint =
            std::abs(x - beamXStart) <= endpointTolerance ||
            std::abs(x - beamXEnd) <= endpointTolerance;

        int tipWidth = 0;
        const int tipY = beamY - 2;
        if (tipY >= 0) {
            const int left = std::max(0, cvRound(x) - 7);
            const int right = std::min(binary.cols - 1, cvRound(x) + 7);
            for (int xx = left; xx <= right; ++xx) {
                if (binary.at<uchar>(tipY, xx) > 0) {
                    ++tipWidth;
                }
            }
        }
        if (nearBeamEndpoint && tipWidth < 6) {
            continue;
        }

        LoadCandidate candidate;
        candidate.kind = LoadKind::PointForce;
        candidate.direction = LoadDirection::Down;
        candidate.startPoint = cv::Point2f(
            static_cast<float>(x), static_cast<float>(stroke.topY));
        candidate.endPoint = applicationPoint;
        candidate.applicationPoint = applicationPoint;
        candidate.arrowCount = 1;
        candidate.confidence = nearBeamEndpoint ? 0.76 : 0.64;
        candidate.needsReview = true;
        candidate.memberIndices = findOverlappingMembers(structure, x, x);
        result.candidates.push_back(std::move(candidate));
    }

    // Part 3: detect a couple represented by a vertical connector and two
    // horizontal arrow arms pointing in opposite directions. This is a
    // conservative geometry cue; it does not read the M/qa^2 text.
    const int momentVerticalKernelHeight = std::max(
        8, cvRound(beamLength * 0.12));
    const cv::Mat momentVerticalKernel = cv::getStructuringElement(
        cv::MORPH_RECT, cv::Size(1, momentVerticalKernelHeight));
    cv::Mat momentVerticalMask;
    cv::morphologyEx(binary, momentVerticalMask, cv::MORPH_OPEN,
                     momentVerticalKernel);
    const auto momentStems = verticalClusters(
        momentVerticalMask, 0, 0,
        std::max(10, cvRound(beamLength * 0.12)), 8);
    const auto horizontalBlobs = findHorizontalLoadBlobs(
        binary, std::max(8, cvRound(beamLength * 0.035)));

    std::vector<double> acceptedCoupleXs;
    for (const auto &stem : momentStems) {
        const double stemX = stem.centerX;
        const double stemHeight = stem.bottomY - stem.topY + 1.0;
        if (stemX < beamXStart - 8.0 || stemX > beamXEnd + 8.0 ||
            stemHeight < std::max(14.0, beamLength * 0.12) ||
            stem.topY >= beamY - 5 || stem.bottomY <= beamY + 5) {
            continue;
        }

        const HorizontalLoadBlob *topBlob = nullptr;
        int topDirection = 0;
        double bestTopY = -1.0;
        for (const auto &blob : horizontalBlobs) {
            const double centerY = blob.y + blob.height * 0.5;
            if (centerY >= beamY - 5.0 ||
                centerY < beamY - beamLength * 0.38 ||
                stemX < blob.x - 4.0 ||
                stemX > blob.x + blob.width + 4.0) {
                continue;
            }
            const int direction = inferArrowArmDirection(blob, stemX, beamLength);
            if (direction != 0 && centerY > bestTopY) {
                bestTopY = centerY;
                topBlob = &blob;
                topDirection = direction;
            }
        }

        const HorizontalLoadBlob *bottomBlob = nullptr;
        int bottomDirection = 0;
        double bestBottomY = std::numeric_limits<double>::max();
        for (const auto &blob : horizontalBlobs) {
            const double centerY = blob.y + blob.height * 0.5;
            if (centerY <= beamY + 5.0 ||
                centerY > beamY + beamLength * 0.25 ||
                stemX < blob.x - 4.0 ||
                stemX > blob.x + blob.width + 4.0) {
                continue;
            }
            const int direction = inferArrowArmDirection(blob, stemX, beamLength);
            if (direction != 0 && blob.width <= beamLength * 0.28 &&
                centerY < bestBottomY) {
                bestBottomY = centerY;
                bottomBlob = &blob;
                bottomDirection = direction;
            }
        }

        if (!topBlob || !bottomBlob || topDirection == bottomDirection) continue;

        bool duplicate = false;
        for (const double previousX : acceptedCoupleXs) {
            if (std::abs(previousX - stemX) <= std::max(6.0, beamLength * 0.035)) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;

        LoadCandidate candidate;
        candidate.kind = LoadKind::Couple;
        candidate.direction = LoadDirection::Unknown;
        candidate.momentSense =
            (topDirection < 0 && bottomDirection > 0)
                ? MomentSense::CounterClockwise
                : MomentSense::Clockwise;
        candidate.startPoint = cv::Point2f(
            static_cast<float>(stemX),
            static_cast<float>(topBlob->y + topBlob->height * 0.5));
        candidate.endPoint = cv::Point2f(
            static_cast<float>(stemX),
            static_cast<float>(bottomBlob->y + bottomBlob->height * 0.5));
        candidate.applicationPoint = cv::Point2f(
            static_cast<float>(stemX), static_cast<float>(beamY));
        const double topTipX = topDirection < 0
            ? topBlob->x : topBlob->x + topBlob->width - 1.0;
        const double bottomTipX = bottomDirection < 0
            ? bottomBlob->x : bottomBlob->x + bottomBlob->width - 1.0;
        candidate.arrowCenters.emplace_back(
            static_cast<float>(topTipX), candidate.startPoint.y);
        candidate.arrowCenters.emplace_back(
            static_cast<float>(bottomTipX), candidate.endPoint.y);
        candidate.arrowCount = 2;
        candidate.confidence = 0.68;
        candidate.needsReview = true;
        candidate.memberIndices = findOverlappingMembers(
            structure, stemX, stemX);
        result.candidates.push_back(std::move(candidate));
        acceptedCoupleXs.push_back(stemX);
    }

    // Part 4: draw concise overlays. The original image remains unchanged.
    int distributedId = 0;
    int pointId = 0;
    int coupleId = 0;
    for (const auto &candidate : result.candidates) {
        if (candidate.kind == LoadKind::Distributed) {
            ++distributedId;
            const cv::Scalar color(0, 145, 255); // orange
            for (const auto &arrowPoint : candidate.arrowCenters) {
                const cv::Point top(
                    cvRound(arrowPoint.x),
                    std::max(0, cvRound(candidate.startPoint.y) + 3));
                const cv::Point bottom(
                    cvRound(arrowPoint.x),
                    std::max(0, beamY - 4));
                cv::arrowedLine(result.annotated, top, bottom, color,
                                1, cv::LINE_AA, 0, 0.28);
            }
            cv::line(result.annotated,
                     cv::Point(cvRound(candidate.startPoint.x),
                               cvRound(candidate.startPoint.y)),
                     cv::Point(cvRound(candidate.endPoint.x),
                               cvRound(candidate.endPoint.y)),
                     color, 2, cv::LINE_AA);
            drawLoadLabel(result.annotated,
                "q" + std::to_string(distributedId) + "?",
                cv::Point(cvRound(candidate.startPoint.x),
                          cvRound(candidate.startPoint.y) - 7), color);
        } else if (candidate.kind == LoadKind::PointForce) {
            ++pointId;
            const cv::Scalar color(0, 0, 230); // red
            cv::arrowedLine(result.annotated,
                cv::Point(cvRound(candidate.applicationPoint.x),
                          std::max(0, cvRound(candidate.startPoint.y))),
                cv::Point(cvRound(candidate.applicationPoint.x),
                          std::max(0, beamY - 3)),
                color, 2, cv::LINE_AA, 0, 0.30);
            cv::circle(result.annotated, candidate.applicationPoint,
                       4, color, cv::FILLED, cv::LINE_AA);
            drawLoadLabel(result.annotated,
                "F" + std::to_string(pointId) + "?",
                cv::Point(cvRound(candidate.applicationPoint.x) + 5,
                          cvRound(candidate.applicationPoint.y) - 8), color);
        } else {
            ++coupleId;
            const cv::Scalar color(190, 0, 190); // magenta
            const cv::Point stemTop(
                cvRound(candidate.applicationPoint.x),
                cvRound(candidate.startPoint.y));
            const cv::Point stemBottom(
                cvRound(candidate.applicationPoint.x),
                cvRound(candidate.endPoint.y));
            cv::line(result.annotated, stemTop, stemBottom,
                     color, 2, cv::LINE_AA);
            if (candidate.arrowCenters.size() >= 2) {
                cv::arrowedLine(result.annotated, stemTop,
                    cv::Point(cvRound(candidate.arrowCenters[0].x),
                              cvRound(candidate.arrowCenters[0].y)),
                    color, 2, cv::LINE_AA, 0, 0.30);
                cv::arrowedLine(result.annotated, stemBottom,
                    cv::Point(cvRound(candidate.arrowCenters[1].x),
                              cvRound(candidate.arrowCenters[1].y)),
                    color, 2, cv::LINE_AA, 0, 0.30);
            }
            cv::circle(result.annotated, candidate.applicationPoint,
                       4, color, cv::FILLED, cv::LINE_AA);
            const std::string sense =
                candidate.momentSense == MomentSense::CounterClockwise
                    ? "CCW?" : "CW?";
            drawLoadLabel(result.annotated,
                "M" + std::to_string(coupleId) + " " + sense,
                cv::Point(cvRound(candidate.applicationPoint.x) + 5,
                          cvRound(candidate.applicationPoint.y) - 10), color);
        }
    }

    return result;
}



namespace {
#ifdef HAVE_TESSERACT
struct OcrRawWord {
    std::string text;
    cv::Rect box;
    double confidence = 0.0;
};

std::string trimAscii(const std::string &value)
{
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::string compactOcrText(const std::string &value)
{
    std::string result;
    for (const unsigned char ch : value) {
        if (!std::isspace(ch)) result.push_back(static_cast<char>(ch));
    }
    const std::string superscriptTwo = "\xC2\xB2";
    std::size_t position = 0;
    while ((position = result.find(superscriptTwo, position)) != std::string::npos) {
        result.replace(position, superscriptTwo.size(), "2");
        ++position;
    }
    result.erase(std::remove(result.begin(), result.end(), '^'), result.end());
    while (!result.empty() && (result.back() == '.' || result.back() == '-' ||
                               result.back() == '_' || result.back() == '\'')) {
        result.pop_back();
    }
    if (result.rfind("M.=", 0) == 0) result.replace(0, 3, "M=");
    if (result.rfind("M_", 0) == 0) result.replace(0, 2, "M");
    return result;
}

std::string lowerAscii(std::string value)
{
    for (char &ch : value) {
        const unsigned char u = static_cast<unsigned char>(ch);
        ch = static_cast<char>(std::tolower(u));
    }
    return value;
}

bool isJoinableOcrPair(const std::string &leftRaw, const std::string &rightRaw)
{
    const std::string left = compactOcrText(leftRaw);
    const std::string right = compactOcrText(rightRaw);
    if (left.empty() || right.empty()) return false;

    if ((left == "2" || left == "3") && right == "a") return true;
    if (left == "q" && (right == "a" || right == "a2")) return true;
    if ((left == "qa" || left == "=qa" || left == "F=qa" || left == "M=qa" ||
         left == "Mc=qa" || left == "Mz=qa" || left == "Me=qa" ||
         left == "Mg=qa" ||
         left == "M_c=qa") && right == "2") return true;
    if ((left == "M" || left == "M." || left == "Mc" || left == "Mz" ||
         left == "Me" || left == "Mg" || left == "M_c" || left == "F" || left == "F=") &&
        (right == "=" || right == "qa" || right == "q" || right == "c" ||
         right == "=qa" || right == "=q" || right.rfind("c=", 0) == 0 ||
         right.rfind("cqa", 0) == 0 || right.rfind("_c=", 0) == 0 ||
         right == "=qa2" || right == "qa2")) return true;
    if ((left == "M=" || left == "F=" || left == "Mc=" || left == "Mz=" ||
         left == "Me=" || left == "Mg=" || left == "M_c=") &&
        (right == "qa" || right == "q" || right == "qa2")) return true;
    if (left == "=" && (right == "qa" || right == "q")) return true;
    return false;
}

// Detect a small raised glyph at the upper-right of a recognised "qa" token.
// In these textbook diagrams it is commonly the exponent 2 in qa^2. Tesseract
// often drops this tiny glyph, so we use its position and relative size as a
// conservative geometric cue. This is only a text-candidate recovery rule.
bool hasRaisedExponentTwo(const cv::Mat &foreground,
                          const cv::Rect &wordBox,
                          double scale)
{
    if (foreground.empty() || wordBox.empty()) return false;

    const int pad = std::max(3, cvRound(scale * 2.0));
    cv::Rect region(wordBox.x - pad, wordBox.y - pad,
                    wordBox.width + 2 * pad, wordBox.height + 2 * pad);
    region &= cv::Rect(0, 0, foreground.cols, foreground.rows);
    if (region.width < 4 || region.height < 4) return false;

    cv::Mat labels;
    cv::Mat stats;
    cv::Mat centroids;
    const int componentCount = cv::connectedComponentsWithStats(
        foreground(region), labels, stats, centroids, 8, CV_32S);

    struct Component {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
        int area = 0;
    };
    std::vector<Component> components;
    const int minimumArea = std::max(5, cvRound(scale * scale * 0.25));
    int maximumHeight = 0;
    for (int i = 1; i < componentCount; ++i) {
        Component component;
        component.x = stats.at<int>(i, cv::CC_STAT_LEFT);
        component.y = stats.at<int>(i, cv::CC_STAT_TOP);
        component.width = stats.at<int>(i, cv::CC_STAT_WIDTH);
        component.height = stats.at<int>(i, cv::CC_STAT_HEIGHT);
        component.area = stats.at<int>(i, cv::CC_STAT_AREA);
        if (component.area < minimumArea || component.width < 2 ||
            component.height < 3) continue;
        maximumHeight = std::max(maximumHeight, component.height);
        components.push_back(component);
    }
    if (components.size() < 3 || maximumHeight < cvRound(scale * 3.0)) {
        return false;
    }

    std::vector<Component> body;
    for (const auto &component : components) {
        if (component.height >= maximumHeight * 0.62) body.push_back(component);
    }
    if (body.size() < 2) return false;

    int bodyRight = 0;
    int bodyTop = std::numeric_limits<int>::max();
    std::vector<double> bodyHeights;
    std::vector<double> bodyBottoms;
    for (const auto &component : body) {
        bodyRight = std::max(bodyRight, component.x + component.width);
        bodyTop = std::min(bodyTop, component.y);
        bodyHeights.push_back(component.height);
        bodyBottoms.push_back(component.y + component.height);
    }
    const double bodyHeight = medianValue(bodyHeights);
    const double bodyBottom = medianValue(bodyBottoms);
    if (bodyHeight < 4.0) return false;

    // A printed superscript 2 may be split into two connected components by
    // the low-resolution scan. Group nearby small components before testing
    // its position and combined dimensions.
    std::vector<cv::Rect> smallComponents;
    for (const auto &component : components) {
        if (component.height >= maximumHeight * 0.62) continue;
        if (component.x < bodyRight - cvRound(scale * 1.5)) continue;
        smallComponents.emplace_back(component.x, component.y,
                                     component.width, component.height);
    }

    bool merged = true;
    while (merged) {
        merged = false;
        for (std::size_t i = 0; i < smallComponents.size() && !merged; ++i) {
            for (std::size_t j = i + 1; j < smallComponents.size(); ++j) {
                const cv::Rect &a = smallComponents[i];
                const cv::Rect &b = smallComponents[j];
                const int horizontalGap = std::max(0,
                    std::max(a.x, b.x) - std::min(a.x + a.width, b.x + b.width));
                const int verticalGap = std::max(0,
                    std::max(a.y, b.y) - std::min(a.y + a.height, b.y + b.height));
                if (horizontalGap > cvRound(scale * 2.0) ||
                    verticalGap > cvRound(scale * 2.5)) continue;
                smallComponents[i] |= smallComponents[j];
                smallComponents.erase(smallComponents.begin() +
                                      static_cast<std::ptrdiff_t>(j));
                merged = true;
                break;
            }
        }
    }

    // A superscript is smaller than the base letters, sits to their right,
    // and finishes above the baseline of the main "qa" characters.
    for (const auto &component : smallComponents) {
        const int componentRight = component.x + component.width;
        const int componentBottom = component.y + component.height;
        const bool toRight = component.x >= bodyRight - cvRound(scale * 1.5);
        const bool raised = component.y <= bodyTop + bodyHeight * 0.28 &&
            componentBottom <= bodyBottom - bodyHeight * 0.12;
        const bool plausibleSize = component.height >= bodyHeight * 0.18 &&
            component.height <= bodyHeight * 0.82 &&
            component.width >= scale * 1.2 &&
            component.width <= bodyHeight * 0.85;
        if (toRight && raised && plausibleSize && componentRight > bodyRight) {
            return true;
        }
    }
    return false;
}

std::vector<OcrRawWord> recognizeOcrWords(tesseract::TessBaseAPI &api,
                                          const cv::Mat &ocrImage,
                                          tesseract::PageSegMode pageSegMode,
                                          double minimumConfidence);

std::vector<OcrRawWord> recognizeOcrTextRegions(tesseract::TessBaseAPI &api,
                                                 const cv::Mat &enlargedGray,
                                                 const cv::Mat &cleanedForeground,
                                                 double scale)
{
    std::vector<OcrRawWord> result;
    if (enlargedGray.empty() || cleanedForeground.empty()) return result;

    // Join nearby character components into likely text regions after long
    // beam, dimension and arrow strokes have been suppressed.
    cv::Mat grouped;
    const int horizontalJoin = std::max(7, cvRound(scale * 3.25));
    cv::morphologyEx(cleanedForeground, grouped, cv::MORPH_CLOSE,
        cv::getStructuringElement(cv::MORPH_RECT,
                                  cv::Size(horizontalJoin, std::max(3, cvRound(scale * 0.75)))));

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(grouped, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
    const double minimumArea = scale * scale * 25.0;
    const double minimumWidth = scale * 5.2;
    const double minimumHeight = scale * 4.5;
    const double maximumWidth = enlargedGray.cols * 0.60;
    const double maximumHeight = enlargedGray.rows * 0.30;
    const int padding = std::max(6, cvRound(scale * 2.0));
    const int targetHeight = 88;
    const int border = 18;

    for (const auto &contour : contours) {
        const cv::Rect box = cv::boundingRect(contour);
        const double area = cv::contourArea(contour);
        if (area < minimumArea || box.width < minimumWidth ||
            box.height < minimumHeight || box.width > maximumWidth ||
            box.height > maximumHeight) continue;

        const double aspect = static_cast<double>(box.width) /
            std::max(1, box.height);
        // Narrow arrow shafts and long dimension lines are not text regions.
        if (aspect < 0.52 || aspect > 12.0) continue;

        cv::Rect cropRect(box.x - padding, box.y - padding,
                          box.width + 2 * padding, box.height + 2 * padding);
        cropRect &= cv::Rect(0, 0, enlargedGray.cols, enlargedGray.rows);
        if (cropRect.width < 4 || cropRect.height < 4) continue;

        cv::Mat crop = enlargedGray(cropRect).clone();
        const double roiScale = std::max(1.0,
            static_cast<double>(targetHeight) / std::max(1, crop.rows));
        if (roiScale > 1.01) {
            cv::resize(crop, crop, cv::Size(), roiScale, roiScale, cv::INTER_CUBIC);
        }
        cv::copyMakeBorder(crop, crop, border, border, border, border,
                           cv::BORDER_CONSTANT, cv::Scalar(255));

        // Single-line and single-word modes complement the full-image passes:
        // they focus the OCR engine on one isolated label/formula at a time.
        const std::array<tesseract::PageSegMode, 2> modes = {
            tesseract::PSM_SINGLE_LINE, tesseract::PSM_SINGLE_WORD};
        for (const tesseract::PageSegMode mode : modes) {
            auto words = recognizeOcrWords(api, crop, mode, 12.0);
            for (auto &word : words) {
                const int localX = cvRound((word.box.x - border) / roiScale);
                const int localY = cvRound((word.box.y - border) / roiScale);
                const int localRight = cvRound((word.box.x + word.box.width - border) / roiScale);
                const int localBottom = cvRound((word.box.y + word.box.height - border) / roiScale);
                word.box = cv::Rect(
                    cropRect.x + localX,
                    cropRect.y + localY,
                    std::max(1, localRight - localX),
                    std::max(1, localBottom - localY));
                word.box &= cv::Rect(0, 0, enlargedGray.cols, enlargedGray.rows);
                if (!word.box.empty()) result.push_back(std::move(word));
            }
        }
    }
    return result;
}

std::vector<OcrRawWord> recognizeCoupleFormulaRegions(
    tesseract::TessBaseAPI &api,
    const cv::Mat &enlargedGray,
    const StructureAnalysis &structure,
    const LoadAnalysis &loads,
    double scale)
{
    std::vector<OcrRawWord> result;
    if (enlargedGray.empty() || !structure.beamFound) return result;

    const double beamLength = pointDistance(structure.beamStart, structure.beamEnd);
    if (beamLength <= 1.0) return result;

    // Moment labels are commonly printed just above the upper arrow of a
    // couple. At low scan resolutions they can be too small to form a text
    // contour in the full-image pass. Re-read a bounded ROI around each couple.
    // This is only an OCR recovery pass; semantic association still runs later.
    for (const auto &load : loads.candidates) {
        if (load.kind != LoadKind::Couple) continue;

        const double radiusX = std::clamp(beamLength * 0.40, 30.0, 100.0);
        const double radiusTop = std::clamp(beamLength * 0.48, 36.0, 110.0);
        const double radiusBottom = std::clamp(beamLength * 0.06, 4.0, 14.0);
        const int left = cvRound((load.applicationPoint.x - radiusX) * scale);
        const int top = cvRound((load.applicationPoint.y - radiusTop) * scale);
        const int right = cvRound((load.applicationPoint.x + radiusX) * scale);
        const int bottom = cvRound((load.applicationPoint.y - radiusBottom) * scale);
        cv::Rect roi(left, top, right - left, bottom - top);
        roi &= cv::Rect(0, 0, enlargedGray.cols, enlargedGray.rows);
        if (roi.width < cvRound(18.0 * scale) ||
            roi.height < cvRound(8.0 * scale)) continue;

        cv::Mat crop = enlargedGray(roi).clone();
        const std::array<tesseract::PageSegMode, 2> modes = {
            tesseract::PSM_SINGLE_LINE, tesseract::PSM_SINGLE_WORD};
        for (const auto mode : modes) {
            auto words = recognizeOcrWords(api, crop, mode, 10.0);
            for (auto &word : words) {
                word.box.x += roi.x;
                word.box.y += roi.y;
                result.push_back(std::move(word));
            }
        }
    }
    return result;
}

std::vector<OcrRawWord> mergeOcrWords(std::vector<OcrRawWord> words)
{
    std::sort(words.begin(), words.end(), [](const OcrRawWord &a, const OcrRawWord &b) {
        if (a.box.x != b.box.x) return a.box.x < b.box.x;
        return a.box.y < b.box.y;
    });

    bool changed = true;
    while (changed) {
        changed = false;
        for (std::size_t i = 0; i < words.size() && !changed; ++i) {
            for (std::size_t j = i + 1; j < words.size(); ++j) {
                const cv::Rect &a = words[i].box;
                const cv::Rect &b = words[j].box;
                const int overlap = std::max(0, std::min(a.y + a.height, b.y + b.height) -
                                                std::max(a.y, b.y));
                const double overlapRatio = static_cast<double>(overlap) /
                    std::max(1, std::min(a.height, b.height));
                const int gap = b.x - (a.x + a.width);
                const int maxHeight = std::max(a.height, b.height);
                const int maximumHorizontalOverlap = std::max(
                    2, cvRound(std::min(a.width, b.width) * 0.25));
                if (overlapRatio < 0.35 || gap < -maximumHorizontalOverlap ||
                    gap > std::max(10.0, maxHeight * 0.70)) {
                    continue;
                }
                if (!isJoinableOcrPair(words[i].text, words[j].text)) continue;

                words[i].text += words[j].text;
                words[i].box |= words[j].box;
                words[i].confidence = std::min(words[i].confidence, words[j].confidence);
                words.erase(words.begin() + static_cast<std::ptrdiff_t>(j));
                changed = true;
                break;
            }
        }
    }
    return words;
}

std::vector<OcrRawWord> recognizeOcrWords(tesseract::TessBaseAPI &api,
                                          const cv::Mat &ocrImage,
                                          tesseract::PageSegMode pageSegMode,
                                          double minimumConfidence = 18.0)
{
    std::vector<OcrRawWord> words;
    if (ocrImage.empty()) return words;

    api.SetPageSegMode(pageSegMode);
    api.SetImage(ocrImage.data, ocrImage.cols, ocrImage.rows, 1,
                 static_cast<int>(ocrImage.step));
    if (api.Recognize(nullptr) != 0) return words;

    if (tesseract::ResultIterator *iterator = api.GetIterator()) {
        do {
            char *utf8Text = iterator->GetUTF8Text(tesseract::RIL_WORD);
            if (!utf8Text) continue;
            const std::string text = trimAscii(utf8Text);
            delete[] utf8Text;

            int left = 0;
            int top = 0;
            int right = 0;
            int bottom = 0;
            if (text.empty() || !iterator->BoundingBox(
                    tesseract::RIL_WORD, &left, &top, &right, &bottom)) continue;

            const double confidence = iterator->Confidence(tesseract::RIL_WORD);
            if (confidence < minimumConfidence || right <= left || bottom <= top) continue;
            words.push_back({text, cv::Rect(left, top, right - left, bottom - top), confidence});
        } while (iterator->Next(tesseract::RIL_WORD));
    }
    return mergeOcrWords(std::move(words));
}

bool hasMeaningfulSuperscriptDifference(const std::string &left,
                                        const std::string &right)
{
    const auto isBaseOfSquared = [](const std::string &base, const std::string &squared) {
        return squared.size() == base.size() + 1 &&
               squared.compare(0, base.size(), base) == 0 && squared.back() == '2';
    };
    return isBaseOfSquared(left, right) || isBaseOfSquared(right, left);
}

std::vector<OcrRawWord> deduplicateOcrWords(std::vector<OcrRawWord> words)
{
    std::sort(words.begin(), words.end(), [](const OcrRawWord &a, const OcrRawWord &b) {
        return a.confidence > b.confidence;
    });

    std::vector<OcrRawWord> uniqueWords;
    for (auto &word : words) {
        const std::string normalized = compactOcrText(word.text);
        bool duplicate = false;
        for (auto &kept : uniqueWords) {
            const std::string keptNormalized = compactOcrText(kept.text);
            if (normalized != keptNormalized &&
                !hasMeaningfulSuperscriptDifference(normalized, keptNormalized)) continue;

            const int intersectionWidth = std::max(0,
                std::min(word.box.x + word.box.width, kept.box.x + kept.box.width) -
                std::max(word.box.x, kept.box.x));
            const int intersectionHeight = std::max(0,
                std::min(word.box.y + word.box.height, kept.box.y + kept.box.height) -
                std::max(word.box.y, kept.box.y));
            const double intersectionArea = static_cast<double>(intersectionWidth) *
                                            intersectionHeight;
            const double smallerArea = static_cast<double>(std::max(1,
                std::min(word.box.area(), kept.box.area())));
            if (intersectionArea / smallerArea < 0.45) continue;

            // When one pass finds a superscript 2 and another drops it, keep
            // the more informative mathematical expression if its confidence
            // is still usable. Otherwise retain the higher-confidence result.
            if (hasMeaningfulSuperscriptDifference(normalized, keptNormalized)) {
                const bool wordHasExponent = normalized.size() > keptNormalized.size();
                const bool keptHasExponent = keptNormalized.size() > normalized.size();
                if (wordHasExponent && word.confidence >= 35.0) kept = word;
                else if (!keptHasExponent && word.confidence > kept.confidence) kept = word;
            } else if (word.confidence > kept.confidence) {
                kept = word;
            }
            duplicate = true;
            break;
        }
        if (!duplicate) uniqueWords.push_back(std::move(word));
    }

    // A high-confidence single-letter fragment (for example "M") can
    // overlap a lower-confidence complete formula ("Mc=qa2"). Keep the
    // complete expression and suppress the contained fragment so it does not
    // create duplicate OCR labels or compete with the useful formula.
    for (std::size_t i = 0; i < uniqueWords.size();) {
        const std::string shortText = lowerAscii(compactOcrText(uniqueWords[i].text));
        bool subsumed = false;
        if (shortText.size() == 1 &&
            (shortText == "m" || shortText == "q" || shortText == "f")) {
            for (std::size_t j = 0; j < uniqueWords.size(); ++j) {
                if (i == j) continue;
                const std::string longText = lowerAscii(compactOcrText(uniqueWords[j].text));
                const bool formulaLike = longText.size() >= 3 &&
                    (longText.find('=') != std::string::npos ||
                     longText == "qa" || longText == "qa2");
                if (!formulaLike || longText.rfind(shortText, 0) != 0 ||
                    uniqueWords[j].confidence < 25.0) continue;

                const cv::Rect &a = uniqueWords[i].box;
                const cv::Rect &b = uniqueWords[j].box;
                const int iw = std::max(0, std::min(a.x + a.width, b.x + b.width) -
                                            std::max(a.x, b.x));
                const int ih = std::max(0, std::min(a.y + a.height, b.y + b.height) -
                                            std::max(a.y, b.y));
                const double overlap = static_cast<double>(iw) * ih /
                    std::max(1, a.area());
                if (overlap >= 0.65) {
                    subsumed = true;
                    break;
                }
            }
        }
        if (subsumed) uniqueWords.erase(uniqueWords.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }

    std::sort(uniqueWords.begin(), uniqueWords.end(), [](const OcrRawWord &a, const OcrRawWord &b) {
        if (a.box.x != b.box.x) return a.box.x < b.box.x;
        return a.box.y < b.box.y;
    });
    return uniqueWords;
}

// Keep the canonical OCR token machine-friendly (qa2), but render the
// trailing 2 as a true superscript for the supported structural formula family.
// This is deliberately limited to load-symbol expressions ending in "qa2";
// dimensions such as 2a/3a and node labels are left unchanged.
std::string formatStructuralOcrDisplayText(const std::string &normalized,
                                           OcrCategory category)
{
    if (category != OcrCategory::LoadSymbol) return normalized;

    const std::string lower = lowerAscii(normalized);
    constexpr const char *suffix = "qa2";
    constexpr std::size_t suffixLength = 3;
    if (lower.size() < suffixLength ||
        lower.compare(lower.size() - suffixLength, suffixLength, suffix) != 0) {
        return normalized;
    }

    std::string display = normalized;
    display.replace(display.size() - 1, 1, "\xC2\xB2"); // UTF-8 superscript two: ²
    return display;
}

bool classifyStructuralText(const std::string &normalized, OcrCategory &category)
{
    if (normalized.empty()) return false;
    if (normalized.size() == 1 &&
        ((normalized[0] >= 'A' && normalized[0] <= 'D') ||
         (normalized[0] >= 'b' && normalized[0] <= 'd'))) {
        category = OcrCategory::NodeLabel;
        return true;
    }

    const std::string lower = lowerAscii(normalized);
    static const std::regex dimensionPattern("^[0-9]*a$");
    if (std::regex_match(lower, dimensionPattern)) {
        category = OcrCategory::Dimension;
        return true;
    }

    if (lower == "q" || lower == "qa" || lower == "qa2" ||
        lower == "f=qa" || lower == "f=qa2" ||
        lower == "m=qa" || lower == "m=qa2" ||
        lower == "mc=qa" || lower == "mc=qa2" || lower == "m_c=qa2" ||
        lower == "f" || lower == "m") {
        category = OcrCategory::LoadSymbol;
        return true;
    }
    return false;
}

double distancePointToSegment(const cv::Point2f &point,
                              const cv::Point2f &start,
                              const cv::Point2f &end);

bool isNearLoadKind(const cv::Point2f &point,
                    LoadKind kind,
                    const StructureAnalysis &structure,
                    const LoadAnalysis &loads)
{
    const double beamLength = structure.beamFound
        ? pointDistance(structure.beamStart, structure.beamEnd) : 0.0;
    const double limit = kind == LoadKind::Distributed
        ? std::max(18.0, beamLength * 0.36)
        : std::max(24.0, beamLength * 0.55);

    for (const auto &load : loads.candidates) {
        if (load.kind != kind) continue;
        const double distance = kind == LoadKind::Distributed
            ? distancePointToSegment(point, load.startPoint, load.endPoint)
            : pointDistance(point, load.applicationPoint);
        if (distance <= limit) return true;
    }
    return false;
}

std::string normalizeStructuralOcrText(const OcrRawWord &word,
                                       const cv::Mat &cleanedForeground,
                                       double scale,
                                       const StructureAnalysis &structure,
                                       const LoadAnalysis &loads)
{
    const std::string compact = compactOcrText(word.text);
    const std::string lower = lowerAscii(compact);
    const cv::Point2f center(
        static_cast<float>((word.box.x + word.box.width * 0.5) / scale),
        static_cast<float>((word.box.y + word.box.height * 0.5) / scale));
    const bool raisedTwo = hasRaisedExponentTwo(cleanedForeground, word.box, scale);

    // Tesseract commonly reads a small subscript c as z/e, or separates the
    // equation part from M. Recover the common textbook form M_c = q a^2.
    if (lower == "mz=qa2" || lower == "me=qa2" || lower == "mg=qa2" ||
        lower == "m_c=qa2" || lower == "mc=qa2") {
        return "Mc=qa2";
    }
    if (lower == "mz=qa" || lower == "me=qa" || lower == "mg=qa" ||
        lower == "m_c=qa" || lower == "mc=qa") {
        return raisedTwo ? "Mc=qa2" : "Mc=qa";
    }

    // The exponent 2 is frequently too small for the English OCR model. Use
    // its raised position and smaller connected-component size as a cue.
    if ((lower == "qa" || lower == "gat" || lower == "gta" ||
         lower == "qae" || lower == "qe" || lower == "que" ||
         lower == "gas") && raisedTwo) {
        return "qa2";
    }
    if ((lower == "gat" || lower == "gta" || lower == "qae" ||
         lower == "qe" || lower == "que" || lower == "gas" ||
         lower == "ga") &&
        (isNearLoadKind(center, LoadKind::Couple, structure, loads) ||
         isNearLoadKind(center, LoadKind::PointForce, structure, loads))) {
        return "qa";
    }

    // A q above a distributed-load arrow row is often read as g or 6.
    // Only correct these shapes when their position agrees with the detected
    // distributed-load span; do not globally replace ordinary letters/digits.
    if ((lower == "g" || lower == "6" || lower == "gq" || lower == "6q") &&
        isNearLoadKind(center, LoadKind::Distributed, structure, loads)) {
        return "q";
    }

    if (lower == "qa" && raisedTwo) return "qa2";
    return compact;
}

double distancePointToSegment(const cv::Point2f &point,
                              const cv::Point2f &start,
                              const cv::Point2f &end)
{
    const cv::Point2f direction = end - start;
    const double lengthSquared = dot(direction, direction);
    if (lengthSquared < 1e-9) return pointDistance(point, start);
    const double t = std::clamp(dot(point - start, direction) / lengthSquared, 0.0, 1.0);
    const cv::Point2f projection = start + direction * static_cast<float>(t);
    return pointDistance(point, projection);
}

void associateOcrCandidate(OcrTextCandidate &candidate,
                            const StructureAnalysis &structure,
                            const LoadAnalysis &loads)
{
    const cv::Point2f center(
        static_cast<float>(candidate.boundingBox.x + candidate.boundingBox.width * 0.5),
        static_cast<float>(candidate.boundingBox.y + candidate.boundingBox.height * 0.5));

    double beamLength = structure.beamFound
        ? pointDistance(structure.beamStart, structure.beamEnd) : 0.0;

    if (candidate.category == OcrCategory::NodeLabel && !structure.nodes.empty()) {
        double bestDistance = std::numeric_limits<double>::max();
        int bestIndex = -1;
        for (std::size_t i = 0; i < structure.nodes.size(); ++i) {
            const double distance = pointDistance(center, structure.nodes[i].point);
            if (distance < bestDistance) {
                bestDistance = distance;
                bestIndex = static_cast<int>(i);
            }
        }
        const double limit = std::max(12.0, beamLength * 0.18);
        if (bestIndex >= 0 && bestDistance <= limit) {
            candidate.associationType = OcrAssociationType::Node;
            candidate.associatedIndex = bestIndex;
            candidate.associationDistance = bestDistance;
        }
        return;
    }

    if (candidate.category == OcrCategory::LoadSymbol && !loads.candidates.empty()) {
        // V0.8.0: use the recognised symbol family as a soft semantic cue
        // before nearest-neighbour matching. A q label should prefer a
        // distributed load, F=... a point force, and M=... / qa2 a couple.
        // If the preferred geometric kind is absent, fall back to all loads.
        const std::string text = lowerAscii(candidate.normalizedText);
        int preferredKind = -1;
        if (text == "q") preferredKind = static_cast<int>(LoadKind::Distributed);
        else if (text.rfind("f=", 0) == 0 || text == "f")
            preferredKind = static_cast<int>(LoadKind::PointForce);
        else if (text.rfind("m", 0) == 0 || text == "qa2")
            preferredKind = static_cast<int>(LoadKind::Couple);
        const bool preferredKindExists = preferredKind >= 0 &&
            std::any_of(loads.candidates.begin(), loads.candidates.end(),
                [preferredKind](const LoadCandidate &load) {
                    return static_cast<int>(load.kind) == preferredKind;
                });

        double bestDistance = std::numeric_limits<double>::max();
        int bestIndex = -1;
        for (std::size_t i = 0; i < loads.candidates.size(); ++i) {
            const auto &load = loads.candidates[i];
            if (preferredKindExists && static_cast<int>(load.kind) != preferredKind) {
                continue;
            }
            cv::Point2f target = load.applicationPoint;
            if (load.kind == LoadKind::Distributed) {
                target = (load.startPoint + load.endPoint) * 0.5F;
            }
            const double distance = pointDistance(center, target);
            if (distance < bestDistance) {
                bestDistance = distance;
                bestIndex = static_cast<int>(i);
            }
        }
        const double limit = std::max(24.0, beamLength * 0.55);
        if (bestIndex >= 0 && bestDistance <= limit) {
            candidate.associationType = OcrAssociationType::Load;
            candidate.associatedIndex = bestIndex;
            candidate.associationDistance = bestDistance;
        }
        return;
    }

    if (candidate.category == OcrCategory::Dimension && !structure.members.empty()) {
        double bestDistance = std::numeric_limits<double>::max();
        int bestIndex = -1;
        for (std::size_t i = 0; i < structure.members.size(); ++i) {
            const auto &member = structure.members[i];
            if (member.startNodeIndex < 0 || member.endNodeIndex < 0 ||
                member.startNodeIndex >= static_cast<int>(structure.nodes.size()) ||
                member.endNodeIndex >= static_cast<int>(structure.nodes.size())) continue;
            const auto &start = structure.nodes[static_cast<std::size_t>(member.startNodeIndex)].point;
            const auto &end = structure.nodes[static_cast<std::size_t>(member.endNodeIndex)].point;
            const double distance = distancePointToSegment(center, start, end);
            if (distance < bestDistance) {
                bestDistance = distance;
                bestIndex = static_cast<int>(i);
            }
        }
        const double limit = std::max(30.0, beamLength * 0.35);
        if (bestIndex >= 0 && bestDistance <= limit) {
            candidate.associationType = OcrAssociationType::Member;
            candidate.associatedIndex = bestIndex;
            candidate.associationDistance = bestDistance;
        }
    }
}

#ifdef HAVE_TESSERACT
// Locate the directory that directly contains eng.traineddata. Tesseract's
// Init(datapath, ...) expects the tessdata directory itself, not its parent.
std::filesystem::path locateTessdataDirectory()
{
    std::vector<std::filesystem::path> candidates;

    if (const char *prefix = std::getenv("TESSDATA_PREFIX")) {
        if (*prefix != '\0') {
            const std::filesystem::path envPath = std::filesystem::u8path(prefix);
            candidates.push_back(envPath);
            candidates.push_back(envPath / "tessdata");
        }
    }

    const std::filesystem::path appDir =
        std::filesystem::path(QCoreApplication::applicationDirPath().toStdWString());
    candidates.push_back(appDir / "tessdata");
    candidates.push_back(appDir / "share" / "tessdata");

#ifdef _WIN32
    // Default MSYS2 UCRT64 installation. The launcher also sets
    // TESSDATA_PREFIX from its -MSYS2Root argument for custom installations.
    candidates.emplace_back("C:/msys64/ucrt64/share/tessdata");
#endif

    for (const auto &directory : candidates) {
        std::error_code error;
        if (std::filesystem::is_regular_file(directory / "eng.traineddata", error)) {
            return directory;
        }
    }
    return {};
}
#endif

cv::Scalar ocrCategoryColor(OcrCategory category)
{
    switch (category) {
    case OcrCategory::LoadSymbol: return cv::Scalar(0, 145, 255);  // orange
    case OcrCategory::Dimension: return cv::Scalar(0, 180, 80);    // green
    case OcrCategory::NodeLabel: return cv::Scalar(255, 180, 0);   // cyan/blue
    }
    return cv::Scalar(180, 180, 180);
}

#endif // HAVE_TESSERACT: all OCR-only helpers
} // namespace

OcrAnalysis analyzeStructuralText(const cv::Mat &image,
                                  const cv::Mat &baseAnnotated,
                                  const StructureAnalysis &structure,
                                  const LoadAnalysis &loads)
{
    OcrAnalysis result;
    if (image.empty()) {
        result.message = "没有可供 OCR 识别的图片。";
        return result;
    }
    result.annotated = baseAnnotated.empty() ? toBgrImage(image) : baseAnnotated.clone();

#ifndef HAVE_TESSERACT
    (void)structure;
    (void)loads;
    result.message = "当前程序编译时未启用 Tesseract。请安装 OCR 依赖后重新编译。";
    return result;
#else
    result.engineAvailable = true;

    const std::filesystem::path tessdataDirectory = locateTessdataDirectory();
    if (tessdataDirectory.empty()) {
        result.message = "没有找到 eng.traineddata。程序已检查 TESSDATA_PREFIX、程序目录/tessdata，以及 C:\\msys64\\ucrt64\\share\\tessdata。请确认英文数据文件存在，或通过启动脚本设置数据目录。";
        return result;
    }

    // Pass the exact tessdata directory instead of relying on Tesseract's
    // build-time default path, which may differ in MSYS2 UCRT64 installations.
    const std::string tessdataPath = tessdataDirectory.u8string();
    tesseract::TessBaseAPI api;
    if (api.Init(tessdataPath.c_str(), "eng", tesseract::OEM_LSTM_ONLY) != 0) {
        result.message = "已找到 eng.traineddata，但 Tesseract 初始化失败。数据目录：" + tessdataPath;
        return result;
    }
    result.initialized = true;
    api.SetVariable("preserve_interword_spaces", "1");
    api.SetVariable("tessedit_char_whitelist",
                    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789=+-()[]^_.");

    cv::Mat gray;
    if (image.channels() == 1) gray = image.clone();
    else if (image.channels() == 4) cv::cvtColor(image, gray, cv::COLOR_BGRA2GRAY);
    else cv::cvtColor(image, gray, cv::COLOR_BGR2GRAY);

    const int maxDimension = std::max(gray.cols, gray.rows);
    const double scale = maxDimension <= 500 ? 4.0 : (maxDimension <= 1000 ? 2.5 : 1.5);
    cv::Mat enlarged;
    cv::resize(gray, enlarged, cv::Size(), scale, scale, cv::INTER_CUBIC);

    // OCR uses several image variants. A single aggressive line-removal pass
    // can erase small glyphs and superscripts, so retain an unmodified adaptive
    // threshold variant as well as the original line-cleaned variant.
    cv::Mat adaptiveBinary;
    int adaptiveBlock = std::clamp(cvRound(31.0 * scale / 4.0) | 1, 21, 41);
    if (adaptiveBlock >= std::min(enlarged.cols, enlarged.rows)) {
        adaptiveBlock = std::max(3, (std::min(enlarged.cols, enlarged.rows) - 1) | 1);
    }
    cv::adaptiveThreshold(enlarged, adaptiveBinary, 255,
                          cv::ADAPTIVE_THRESH_GAUSSIAN_C, cv::THRESH_BINARY,
                          adaptiveBlock, 9.0);

    cv::Mat foreground;
    cv::threshold(enlarged, foreground, 0, 255,
                  cv::THRESH_BINARY_INV | cv::THRESH_OTSU);
    const int horizontalLength = std::max(30, foreground.cols / 14);
    const int verticalLength = std::max(30, foreground.rows / 6);
    const cv::Mat horizontalKernel = cv::getStructuringElement(
        cv::MORPH_RECT, cv::Size(horizontalLength, 1));
    const cv::Mat verticalKernel = cv::getStructuringElement(
        cv::MORPH_RECT, cv::Size(1, verticalLength));
    cv::Mat horizontalLines;
    cv::Mat verticalLines;
    cv::morphologyEx(foreground, horizontalLines, cv::MORPH_OPEN, horizontalKernel);
    cv::morphologyEx(foreground, verticalLines, cv::MORPH_OPEN, verticalKernel);
    cv::Mat lineMask;
    cv::bitwise_or(horizontalLines, verticalLines, lineMask);
    cv::dilate(lineMask, lineMask,
               cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));
    cv::Mat cleanedForeground;
    cv::subtract(foreground, lineMask, cleanedForeground);
    cv::morphologyEx(cleanedForeground, cleanedForeground, cv::MORPH_CLOSE,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(2, 2)));
    cv::Mat lineCleaned;
    cv::bitwise_not(cleanedForeground, lineCleaned);

    api.SetSourceResolution(300);
    std::vector<OcrRawWord> rawWords;

    // OCR may be invoked directly after opening an image. Infer the beam/load
    // geometry for contextual text correction when the user has not already
    // run those analysis steps. These remain heuristic candidates.
    StructureAnalysis contextStructure = structure;
    if (!contextStructure.beamFound) {
        contextStructure = analyzeMainBeam(image);
    }
    LoadAnalysis contextLoads = loads;
    if (contextLoads.candidates.empty() && contextStructure.beamFound) {
        contextLoads = analyzeLoads(image, contextStructure);
    }

    // Pass 1: sparse-text recognition on the line-cleaned image. This is close
    // to V0.7.3 and remains useful for labels separated from drawing strokes.
    auto sparseWords = recognizeOcrWords(api, lineCleaned,
                                         tesseract::PSM_SPARSE_TEXT, 18.0);
    rawWords.insert(rawWords.end(), sparseWords.begin(), sparseWords.end());

    // Pass 2: a block-oriented pass on adaptive thresholding. It often keeps
    // superscript digits as separate words (for example q + a2), which can be
    // recombined by mergeOcrWords instead of silently losing the exponent.
    auto blockWords = recognizeOcrWords(api, adaptiveBinary,
                                        tesseract::PSM_SINGLE_BLOCK, 18.0);
    rawWords.insert(rawWords.end(), blockWords.begin(), blockWords.end());

    // Pass 3: sparse-text pass on the same non-line-removed image. This helps
    // recover isolated labels such as q that the morphology pass may suppress.
    auto adaptiveSparseWords = recognizeOcrWords(api, adaptiveBinary,
                                                 tesseract::PSM_SPARSE_TEXT_OSD, 18.0);
    rawWords.insert(rawWords.end(), adaptiveSparseWords.begin(), adaptiveSparseWords.end());

    // Pass 4: locate likely text regions after suppressing long drawing strokes,
    // then recognise each crop independently. This is the main V0.7.5 change:
    // Tesseract no longer has to interpret every beam, support and arrow while
    // trying to read a small q, a, A/B/C/D label or a short formula.
    auto regionWords = recognizeOcrTextRegions(api, enlarged, cleanedForeground, scale);
    rawWords.insert(rawWords.end(), regionWords.begin(), regionWords.end());

    // Additional local pass for formulas adjacent to detected couple geometry.
    // It helps recover compact labels such as qa² that disappear in full-image
    // segmentation, while leaving all non-couple OCR paths unchanged.
    auto coupleFormulaWords = recognizeCoupleFormulaRegions(
        api, enlarged, contextStructure, contextLoads, scale);
    rawWords.insert(rawWords.end(), coupleFormulaWords.begin(), coupleFormulaWords.end());
    api.End();

    rawWords = mergeOcrWords(std::move(rawWords));
    for (auto &word : rawWords) {
        word.text = normalizeStructuralOcrText(
            word, cleanedForeground, scale, contextStructure, contextLoads);
    }
    rawWords = deduplicateOcrWords(std::move(rawWords));
    for (const auto &word : rawWords) {
        std::string normalizedText = compactOcrText(word.text);
        OcrCategory category;
        if (!classifyStructuralText(normalizedText, category)) continue;
        if (category == OcrCategory::NodeLabel && normalizedText.size() == 1) {
            normalizedText.front() = static_cast<char>(
                std::toupper(static_cast<unsigned char>(normalizedText.front())));
        }

        const double wordWidth = word.box.width / scale;
        const double wordHeight = word.box.height / scale;
        const double centerY = (word.box.y + word.box.height * 0.5) / scale;
        if (category == OcrCategory::NodeLabel &&
            (wordWidth > 16.0 || wordWidth > wordHeight * 1.35)) {
            // Support triangles and arrow fragments can resemble A/B. Real
            // single-letter node labels in these diagrams are usually compact.
            continue;
        }
        if (category == OcrCategory::Dimension && contextStructure.beamFound) {
            const double beamLength = pointDistance(
                contextStructure.beamStart, contextStructure.beamEnd);
            const double beamY = (contextStructure.beamStart.y +
                                  contextStructure.beamEnd.y) * 0.5;
            const double minimumOffset = std::max(6.0, beamLength * 0.06);
            // Dimension labels in the supported textbook layouts are placed
            // below the beam. Reject nearby arrow/support fragments that OCR
            // happens to read as a short "a".
            if (centerY < beamY + minimumOffset) continue;
        }

        OcrTextCandidate candidate;
        candidate.rawText = word.text;
        candidate.normalizedText = normalizedText;
        candidate.displayText = formatStructuralOcrDisplayText(normalizedText, category);
        const int x = cvRound(word.box.x / scale);
        const int y = cvRound(word.box.y / scale);
        const int right = cvRound((word.box.x + word.box.width) / scale);
        const int bottom = cvRound((word.box.y + word.box.height) / scale);
        candidate.boundingBox = cv::Rect(
            std::max(0, x), std::max(0, y),
            std::max(1, std::min(image.cols, right) - std::max(0, x)),
            std::max(1, std::min(image.rows, bottom) - std::max(0, y)));
        candidate.confidence = word.confidence;
        candidate.category = category;
        associateOcrCandidate(candidate, contextStructure, contextLoads);
        result.candidates.push_back(std::move(candidate));
    }

    for (const auto &candidate : result.candidates) {
        const cv::Scalar color = ocrCategoryColor(candidate.category);
        cv::rectangle(result.annotated, candidate.boundingBox, color, 1, cv::LINE_AA);
        const cv::Point anchor(candidate.boundingBox.x,
            std::max(12, candidate.boundingBox.y - 3));
        const std::string confidenceText = " " +
            std::to_string(cvRound(candidate.confidence)) + "%";

        // OpenCV's built-in Hershey font does not render UTF-8 superscript
        // glyphs reliably. Draw the formula's final 2 separately at a smaller,
        // raised baseline so the overlay still looks like a real exponent.
        const std::string lowerLabel = lowerAscii(candidate.normalizedText);
        const bool hasQaExponent = candidate.category == OcrCategory::LoadSymbol &&
            lowerLabel.size() >= 3 &&
            lowerLabel.compare(lowerLabel.size() - 3, 3, "qa2") == 0;
        const auto drawLabelPart = [&](const std::string &part,
                                       const cv::Point &origin,
                                       double fontScale) {
            cv::putText(result.annotated, part, origin,
                        cv::FONT_HERSHEY_SIMPLEX, fontScale,
                        cv::Scalar(0, 0, 0), 3, cv::LINE_AA);
            cv::putText(result.annotated, part, origin,
                        cv::FONT_HERSHEY_SIMPLEX, fontScale, color, 1, cv::LINE_AA);
        };

        if (hasQaExponent) {
            const std::string base = candidate.normalizedText.substr(
                0, candidate.normalizedText.size() - 1);
            const cv::Size baseSize = cv::getTextSize(
                base, cv::FONT_HERSHEY_SIMPLEX, 0.34, 1, nullptr);
            const cv::Size exponentSize = cv::getTextSize(
                "2", cv::FONT_HERSHEY_SIMPLEX, 0.23, 1, nullptr);
            drawLabelPart(base, anchor, 0.34);
            drawLabelPart("2", cv::Point(anchor.x + baseSize.width,
                                         std::max(8, anchor.y - 5)), 0.23);
            drawLabelPart(confidenceText,
                cv::Point(anchor.x + baseSize.width + exponentSize.width + 2,
                          anchor.y), 0.34);
        } else {
            drawLabelPart(candidate.normalizedText + confidenceText, anchor, 0.34);
        }
    }

    result.message = result.candidates.empty()
        ? "OCR 已运行，但没有找到符合结构力学符号规则的文字候选。可尝试更清晰或更高分辨率的图片。"
        : "OCR 完成。识别结果为文字候选，仍需人工核对。";
    return result;
#endif
}
