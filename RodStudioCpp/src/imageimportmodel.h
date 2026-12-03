#pragma once
#include "model.h"
#include <QJsonObject>

struct ImageReviewNode {
    QString id, label, support, wall;
    bool hinge=false;
};
struct ImageReviewMember {
    QString id, a, b, length, source;
};
struct ImageReviewLoad {
    QString sourceId, type, target, magnitude, direction, start, end;
    bool included=true;
};
struct ImageReview {
    QString name;
    QVector<ImageReviewNode> nodes;
    QVector<ImageReviewMember> members;
    QVector<ImageReviewLoad> loads;
    QStringList warnings;
    QJsonObject evidence;
    bool confirmed=false;
};

ImageReview makeImageReview(const QJsonObject &recognition);
Model confirmedImageModel(const ImageReview &review);
QJsonObject imageReviewJson(const ImageReview &review);
