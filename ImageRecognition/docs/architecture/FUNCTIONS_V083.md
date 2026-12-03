# 函数与具名调用索引（390eff9）

共 4 个 .cpp、4536 行、92 个具名函数/构造函数定义。

此表按源码定义和函数体中的具名调用生成，包含 ImagePane 的类内方法；不是编译器调用图。
局部 lambda、Qt 信号分发、重载目标和间接调用由架构审查文档补充。条件编译分支均列出。

## src/main.cpp

14 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `main` | 5 | — |

## src/mainwindow.cpp

1155 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `supportTypeJson` | 33 | — |
| `supportTypeChinese` | 44 | — |
| `ImagePane` | 58 | — |
| `setImage` | 83 | `updatePixmap` |
| `resizeEvent` | 95 | `updatePixmap` |
| `updatePixmap` | 102 | — |
| `MainWindow::MainWindow` | 122 | `ImagePane`, `detectLines`, `generateModelDraft`, `openImage`, `recognizeLoads`, `recognizeStructure`, `recognizeText`, `saveResults`, `showPreprocessing` |
| `MainWindow::openImage` | 212 | `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::showPreprocessing` | 270 | `makeBinaryPreview`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::detectLines` | 284 | `detectStructureLines`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeStructure` | 321 | `analyzeMainBeam`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeLoads` | 390 | `analyzeLoads`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeText` | 440 | `analyzeStructuralText`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::generateModelDraft` | 509 | `analyzeLoads`, `analyzeMainBeam`, `analyzeStructuralText`, `annotateModelDraftOverlay`, `buildStructuralModelDraft`, `detectStructureLines`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::saveResults` | 601 | `writeImageUnicode`, `writeJson` |
| `MainWindow::updateInformation` | 650 | — |
| `MainWindow::matToImage` | 655 | — |
| `MainWindow::writeImageUnicode` | 677 | — |
| `MainWindow::writeJson` | 693 | `supportTypeChinese`, `supportTypeJson` |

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

2482 行。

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
| `trimAscii` | 1478 | — |
| `compactOcrText` | 1486 | — |
| `lowerAscii` | 1508 | — |
| `isJoinableOcrPair` | 1517 | `compactOcrText` |
| `hasRaisedExponentTwo` | 1546 | `medianValue` |
| `recognizeOcrTextRegions` | 1667 | `recognizeOcrWords` |
| `recognizeCoupleFormulaRegions` | 1744 | `pointDistance`, `recognizeOcrWords` |
| `mergeOcrWords` | 1791 | `isJoinableOcrPair` |
| `recognizeOcrWords` | 1831 | `mergeOcrWords`, `trimAscii` |
| `hasMeaningfulSuperscriptDifference` | 1866 | — |
| `deduplicateOcrWords` | 1876 | `compactOcrText`, `hasMeaningfulSuperscriptDifference`, `lowerAscii` |
| `formatStructuralOcrDisplayText` | 1967 | `lowerAscii` |
| `classifyStructuralText` | 1985 | `lowerAscii` |
| `isNearLoadKind` | 2017 | `distancePointToSegment`, `pointDistance` |
| `normalizeStructuralOcrText` | 2038 | `compactOcrText`, `hasRaisedExponentTwo`, `isNearLoadKind`, `lowerAscii` |
| `distancePointToSegment` | 2089 | `dot`, `pointDistance` |
| `associateOcrCandidate` | 2101 | `distancePointToSegment`, `lowerAscii`, `pointDistance` |
| `locateTessdataDirectory` | 2203 | — |
| `ocrCategoryColor` | 2236 | — |
| `analyzeStructuralText` | 2248 | `analyzeLoads`, `analyzeMainBeam`, `associateOcrCandidate`, `classifyStructuralText`, `compactOcrText`, `deduplicateOcrWords`, `formatStructuralOcrDisplayText`, `locateTessdataDirectory`, `lowerAscii`, `mergeOcrWords`, `normalizeStructuralOcrText`, `ocrCategoryColor`, `pointDistance`, `recognizeCoupleFormulaRegions`, `recognizeOcrTextRegions`, `recognizeOcrWords`, `toBgrImage` |
