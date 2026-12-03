#include "vision.h"
#include "test_support.h"
#include <opencv2/imgproc.hpp>
#include <cmath>
#include <iostream>

int main()
{
    try {
        CHECK(makeBinaryPreview({}).empty());
        CHECK(detectStructureLines({}).lines.empty());
        CHECK(!analyzeMainBeam({}).beamFound);
        CHECK(analyzeLoads({}, {}).candidates.empty());
        // Independent synthetic drawing, unrelated to the four textbook fixtures.
        cv::Mat gray(120, 240, CV_8UC1, cv::Scalar(255));
        cv::line(gray, {25, 60}, {215, 60}, cv::Scalar(0), 2);
        cv::Mat bgr, bgra;
        cv::cvtColor(gray, bgr, cv::COLOR_GRAY2BGR);
        cv::cvtColor(gray, bgra, cv::COLOR_GRAY2BGRA);
        for (const auto &image : {gray, bgr, bgra}) {
            const auto saved = image.clone();
            const auto s = analyzeMainBeam(image);
            std::cout << "Synthetic beam endpoints: " << s.beamStart << " -> " << s.beamEnd << '\n';
            CHECK(s.beamFound);
            CHECK(std::abs(s.beamStart.y - 60) < 2);
            // Blur/line thickness and even morphology anchors can move the
            // raster endpoints a few pixels; this checks approximate geometry.
            CHECK(std::abs(s.beamStart.x - 25) <= 4);
            CHECK(std::abs(s.beamEnd.x - 215) <= 4);
            CHECK(s.supportCandidates.empty());
            CHECK(s.nodes.size() == 2 && s.members.size() == 1);
            const auto lines = detectStructureLines(image);
            CHECK(!lines.lines.empty());
            CHECK(lines.annotated.channels() == 3);
            CHECK(analyzeLoads(image, s).candidates.empty());
            CHECK(cv::norm(image, saved, cv::NORM_INF) == 0);
        }
        std::cout << "PASS: empty vision inputs and independent gray/BGR/BGRA beam, no invented supports/loads\n";
        return 0;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
