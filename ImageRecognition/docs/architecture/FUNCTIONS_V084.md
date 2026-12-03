# 函数与具名调用索引（current working tree）

共 7 个 .cpp、4659 行、97 个具名函数/构造函数定义。

此表按源码定义和函数体中的具名调用生成，包含 ImagePane 的类内方法；不是编译器调用图。
局部 lambda、Qt 信号分发、重载目标和间接调用由架构审查文档补充。条件编译分支均列出。

## src/application/recognition_workflow.cpp

20 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `RecognitionWorkflow::run` | 4 | `analyzeLoads`, `analyzeMainBeam`, `analyzeStructuralText`, `annotateModelDraftOverlay`, `buildStructuralModelDraft`, `detectStructureLines` |

## src/cli/main.cpp

92 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `absolutePath` | 15 | — |
| `main` | 22 | `absolutePath`, `run`, `writeLegacyResultJson` |

## src/infrastructure/result_json.cpp

505 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `supportTypeJson` | 10 | — |
| `supportTypeChinese` | 21 | — |
| `makeLegacyResultJson` | 33 | `supportTypeChinese`, `supportTypeJson` |
| `writeLegacyResultJson` | 492 | `makeLegacyResultJson` |

## src/main.cpp

14 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `main` | 5 | — |

## src/mainwindow.cpp

657 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `ImagePane` | 33 | — |
| `setImage` | 58 | `updatePixmap` |
| `resizeEvent` | 70 | `updatePixmap` |
| `updatePixmap` | 77 | — |
| `MainWindow::MainWindow` | 97 | `ImagePane`, `detectLines`, `generateModelDraft`, `openImage`, `recognizeLoads`, `recognizeStructure`, `recognizeText`, `saveResults`, `showPreprocessing` |
| `MainWindow::openImage` | 187 | `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::showPreprocessing` | 245 | `makeBinaryPreview`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::detectLines` | 259 | `detectStructureLines`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeStructure` | 296 | `analyzeMainBeam`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeLoads` | 365 | `analyzeLoads`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeText` | 415 | `analyzeStructuralText`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::generateModelDraft` | 484 | `matToImage`, `run`, `setImage`, `updateInformation` |
| `MainWindow::saveResults` | 556 | `writeImageUnicode`, `writeJson` |
| `MainWindow::updateInformation` | 605 | — |
| `MainWindow::matToImage` | 610 | — |
| `MainWindow::writeImageUnicode` | 632 | — |
| `MainWindow::writeJson` | 648 | `writeLegacyResultJson` |

## src/model.cpp

885 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `compactLower` | 22 | — |
| `distanceBetween` | 33 | — |
| `projectToSegment` | 39 | `distanceBetween` |
| `beamParameter` | 64 | — |
| `findNearestNode` | 78 | `distanceBetween` |
| `addLoadApplicationNode` | 95 | `distanceBetween` |
| `loadExpressionSpecificity` | 111 | `compactLower` |
| `createMembersFromSourceTopology` | 127 | `beamParameter`, `distanceBetween`, `projectToSegment` |
| `dimensionCoefficient` | 220 | `symbolicDimensionExpression` |
| `addDimensionInferredNodes` | 234 | `dimensionCoefficient`, `distanceBetween`, `projectToSegment` |
| `associateNodeLabels` | 354 | `findNearestNode` |
| `associateDimensions` | 384 | `projectToSegment`, `symbolicDimensionExpression` |
| `inferMissingDimensionsFromEqualPixelSegments` | 433 | `beamParameter` |
| `attachSupports` | 489 | `findNearestNode` |
| `membersIncidentToNode` | 511 | — |
| `membersOverlappingDistributedLoad` | 524 | `beamParameter`, `distanceBetween` |
| `attachLoads` | 553 | `findNearestNode`, `loadExpressionSpecificity`, `membersIncidentToNode`, `membersOverlappingDistributedLoad`, `projectToSegment`, `structuralLoadExpression` |
| `symbolicDimensionExpression` | 650 | `compactLower` |
| `structuralLoadExpression` | 666 | `compactLower` |
| `annotateModelDraftOverlay` | 683 | — |
| `buildStructuralModelDraft` | 734 | `addDimensionInferredNodes`, `addLoadApplicationNode`, `associateDimensions`, `associateNodeLabels`, `attachLoads`, `attachSupports`, `beamParameter`, `createMembersFromSourceTopology`, `distanceBetween`, `inferMissingDimensionsFromEqualPixelSegments`, `projectToSegment` |

## src/vision.cpp

2486 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `cross` | 43 | — |
| `dot` | 48 | — |
| `normalized` | 53 | — |
| `angleDifferenceRadians` | 63 | — |
| `segmentAngle` | 72 | — |
| `pointDistance` | 85 | — |
| `canMerge` | 91 | `angleDifferenceRadians`, `dot`, `normalized`, `pointDistance`, `segmentAngle` |
| `mergePair` | 140 | `dot`, `normalized` |
| `mergeCollinearSegments` | 170 | `canMerge`, `mergePair` |
| `findIntersections` | 190 | `cross`, `pointDistance` |
| `toGray` | 263 | — |
| `makeBinaryPreview` | 281 | `toGray` |
| `detectStructureLines` | 303 | `findIntersections`, `makeBinaryPreview`, `mergeCollinearSegments`, `pointDistance`, `toGray` |
| `hasInkNear` | 387 | — |
| `findSupportPatterns` | 404 | `hasInkNear` |
| `hasFixedEndBoundary` | 482 | — |
| `countSupportHorizontalBars` | 517 | — |
| `classifySupportCandidate` | 559 | `countSupportHorizontalBars` |
| `supportColor` | 591 | — |
| `supportShortLabel` | 602 | — |
| `addOrMergeNode` | 613 | — |
| `toBgrImage` | 631 | — |
| `analyzeMainBeam` | 646 | `addOrMergeNode`, `classifySupportCandidate`, `findSupportPatterns`, `hasFixedEndBoundary`, `makeBinaryPreview`, `pointDistance`, `supportColor`, `supportShortLabel`, `toBgrImage` |
| `findHorizontalLoadBlobs` | 857 | — |
| `inferArrowArmDirection` | 912 | — |
| `medianValue` | 939 | — |
| `verticalClusters` | 952 | — |
| `isNearSupport` | 1009 | `pointDistance` |
| `findOverlappingMembers` | 1021 | — |
| `drawLoadLabel` | 1046 | — |
| `analyzeLoads` | 1060 | `drawLoadLabel`, `findHorizontalLoadBlobs`, `findOverlappingMembers`, `inferArrowArmDirection`, `isNearSupport`, `makeBinaryPreview`, `medianValue`, `toBgrImage`, `verticalClusters` |
| `trimAscii` | 1479 | — |
| `compactOcrText` | 1487 | — |
| `lowerAscii` | 1509 | — |
| `isJoinableOcrPair` | 1518 | `compactOcrText` |
| `hasRaisedExponentTwo` | 1547 | `medianValue` |
| `recognizeOcrTextRegions` | 1668 | `recognizeOcrWords` |
| `recognizeCoupleFormulaRegions` | 1745 | `pointDistance`, `recognizeOcrWords` |
| `mergeOcrWords` | 1792 | `isJoinableOcrPair` |
| `recognizeOcrWords` | 1832 | `mergeOcrWords`, `trimAscii` |
| `hasMeaningfulSuperscriptDifference` | 1867 | — |
| `deduplicateOcrWords` | 1877 | `compactOcrText`, `hasMeaningfulSuperscriptDifference`, `lowerAscii` |
| `formatStructuralOcrDisplayText` | 1968 | `lowerAscii` |
| `classifyStructuralText` | 1986 | `lowerAscii` |
| `isNearLoadKind` | 2018 | `distancePointToSegment`, `pointDistance` |
| `normalizeStructuralOcrText` | 2039 | `compactOcrText`, `hasRaisedExponentTwo`, `isNearLoadKind`, `lowerAscii` |
| `distancePointToSegment` | 2090 | `dot`, `pointDistance` |
| `associateOcrCandidate` | 2102 | `distancePointToSegment`, `lowerAscii`, `pointDistance` |
| `locateTessdataDirectory` | 2204 | — |
| `ocrCategoryColor` | 2237 | — |
| `analyzeStructuralText` | 2250 | `analyzeLoads`, `analyzeMainBeam`, `associateOcrCandidate`, `classifyStructuralText`, `compactOcrText`, `deduplicateOcrWords`, `formatStructuralOcrDisplayText`, `locateTessdataDirectory`, `lowerAscii`, `mergeOcrWords`, `normalizeStructuralOcrText`, `ocrCategoryColor`, `pointDistance`, `recognizeCoupleFormulaRegions`, `recognizeOcrTextRegions`, `recognizeOcrWords`, `toBgrImage` |
