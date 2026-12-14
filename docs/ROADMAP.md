# Lablee: Dataset Labeling Tool
## Product scope and task roadmap

> **Tracking.** This file is the single source of truth for tasks and versions. The GitHub milestones, labels and issues are generated from it by `scripts/github_setup.py`, and the process around them is described in [PLANNING.md](PLANNING.md). Hardening work for the current `0.1.x` line is listed in `.github/planning/hardening.json`.

**Current released version:** `0.1.23` (patch line of `0.1.0`; roadmap tasks start at `0.2.0`) 
**Product:** Lablee (native C++17 / Qt 6 desktop app for Linux, Windows, and macOS) 
**Purpose:** A practical dataset creation and annotation application for computer-vision workflows.

> This roadmap covers computer-vision tasks only, and only those that fit a dataset-labeling application. It does not cover Hailo hardware, model deployment, inference runtimes, or accelerator compatibility. Audio, speech, and text-only (NLP) tasks are out of scope.

> **Status source:** The "Released" entries below follow the project README for `0.1.0`. Anything the README does not describe is marked as not documented rather than assumed.

---

## 1. Product principles

Lablee should make it possible to:

- Create projects and organize image, video, and point-cloud datasets.
- Import, review, annotate, and export data.
- Define reusable classes and class attributes.
- Support manual annotation as the reliable baseline.
- Offer optional model-assisted labeling (teacher models) without making it a requirement. This shipped in `0.1.0` and stays optional.
- Preserve annotation geometry and metadata when importing or exporting supported formats.
- Keep task types explicit so incompatible annotation formats and tools are not mixed together.
- Treat model capabilities (such as zero-shot detection, classification, or segmentation) as optional assistance, not as separate annotation tasks. The underlying annotation task is what Lablee supports.

A task should only be considered supported when its annotation UI, data model, validation, project workflow, and export path are implemented - not merely because its name appears in a task selector.

---

## 2. Task roadmap

Entries marked **Released** are in `0.1.0`. Versions for everything else are **planned introduction versions**, not claims that the features already exist, and can be adjusted as priorities change.

### 2.1 Released in `0.1.0`

The original roadmap spread these across `0.1.0` to `0.4.0`. The first release shipped them together, so the remaining roadmap has been renumbered from `0.2.0`.

| Task | Status | Annotation tools | Default output |
|---|---|---|---|
| Object Detection (2D) | Released | Box | YOLO detection |
| Oriented Object Detection (OBB) | Released | Oriented box: 3 clicks (edge start, edge end, width), rotation handle | YOLO OBB |
| Instance Segmentation | Released | Polygon, with vertex insert and delete | YOLO segmentation |
| Object Detection + Instance Segmentation | Released | Polygon and Box in the same image document | YOLO segmentation and YOLO detection |
| 3D Cuboid Annotation (image-based) | Released | Cuboid: drag the front face, then click for depth | YOLO pose with 8 keypoints |

**Scope note on 3D:** The released cuboid task is a 2D image annotation (eight projected corners). It has no camera calibration and no point-cloud support, so it is not the same as the planned point-cloud 3D Object Detection task (`0.7.0`). Keep the two names distinct in the UI and documentation to avoid confusion.

### 2.2 Core roadmap (remaining)

| Task | Planned version | Data and annotation required | Scope |
|---|---:|---|---|
| Image Classification | `0.2.0` | Image-level class labels; optionally support multi-label classification | Planned |
| Semantic Segmentation | `0.3.0` | Pixel-level class masks, where pixels belong to classes rather than individual object instances | Planned |
| Keypoint / Landmark Annotation | `0.4.0` | Named keypoints, visibility states, and optional skeleton connections (general schemas, beyond the fixed 8-point cuboid) | Planned |
| Video Object Detection | `0.5.0` | Frame-level bounding boxes with timestamps and frame references | Planned |
| Multi-Object Tracking (MOT) | `0.6.0` | Frame-level boxes with persistent track IDs across frames | Planned |
| 3D Object Detection (Point Clouds) | `0.7.0` | 3D point clouds with class-labeled 3D cuboids, including position, dimensions, orientation, and camera calibration | Planned; separate 3D workflow |

### 2.3 Extended roadmap (additional vision tasks)

These tasks build on the core roadmap and reuse its geometry, project, and export infrastructure where possible. Order and grouping are proposals.

#### Segmentation and fine-grained localization

| Task | Planned version | Data and annotation required | Scope |
|---|---:|---|---|
| Panoptic Segmentation | `0.8.0` | Semantic class labels for every pixel plus separate instance masks for countable objects | Planned |
| Image Matting | `0.9.0` | Alpha mattes for fine foreground boundaries (hair, fur, transparency), often trimap-assisted | Planned |
| Anomaly / Defect Detection | `0.10.0` | Normal/defective image tags, plus boxes or masks around defects | Planned |
| Crowd Counting | `0.11.0` | Point annotations (for example one per head), with optional density map generation | Planned |

#### Text and document understanding

| Task | Planned version | Data and annotation required | Scope |
|---|---:|---|---|
| Text Detection and Recognition (OCR) | `0.12.0` | Boxes, quadrilaterals, or polygons around text regions, with transcribed text; includes handwriting recognition | Planned |
| Document Layout Analysis | `0.13.0` | Region labels such as title, paragraph, table, figure, and header, with reading order | Planned |
| Table Structure Recognition | `0.14.0` | Table, row, column, and cell structure, including merged cells | Planned |
| Key Information Extraction | `0.15.0` | Field labels and values for receipts, IDs, and invoices, linked to text regions | Planned |

#### Vision-language tasks

| Task | Planned version | Data and annotation required | Scope |
|---|---:|---|---|
| Visual Grounding / Referring Expression | `0.16.0` | Boxes or masks linked to text phrases | Planned |
| Image Captioning | `0.17.0` | One or more written descriptions per image, with review workflow | Planned |
| Visual Question Answering (VQA) | `0.18.0` | Question-answer pairs about each image | Planned |
| Image Retrieval and Text-Image Retrieval | `0.19.0` | Relevance labels, matching and non-matching image pairs, and image-text pairs | Planned |
| Image Quality Assessment | `0.20.0` | Human-rated quality scores or rankings per image | Planned |

#### Faces, people, and attributes

| Task | Planned version | Data and annotation required | Scope |
|---|---:|---|---|
| Attribute and Expression Labeling | `0.21.0` | Per-image or per-object attributes: face attributes, age/gender, emotion/expression (categorical or valence-arousal), gaze direction vectors, gesture and sign labels | Planned; requires sensitive-attribute handling |
| Identity Labeling (Face Recognition, Person and Vehicle Re-ID) | `0.22.0` | Identity labels across images, frames, and cameras | Planned; requires privacy controls |
| Fine-Grained Recognition | `0.23.0` | Expert labels for species, car models, or product variants, with hierarchical classes | Planned |

#### Scene understanding

| Task | Planned version | Data and annotation required | Scope |
|---|---:|---|---|
| Scene Graph Generation | `0.24.0` | Objects plus subject-predicate-object relationships | Planned |
| Human-Object Interaction Detection | `0.25.0` | Person box, object box, and interaction label | Planned |
| Feature Matching / Correspondence | `0.26.0` | Matched point pairs across two or more images | Planned |
| 6DoF Object Pose Estimation | `0.27.0` | 3D rotation and translation per object, often aligned to CAD models | Planned |

#### Video

| Task | Planned version | Data and annotation required | Scope |
|---|---:|---|---|
| Video Classification / Action Recognition | `0.28.0` | A label per clip or temporal segment | Planned |
| Temporal Action Localization | `0.29.0` | Start time, end time, and action class per segment | Planned |
| Video Object Segmentation | `0.30.0` | Per-frame masks tracked over time | Planned |
| Video Captioning and Video QA | `0.31.0` | Text descriptions and question-answer pairs for clips | Planned |

#### 3D, depth, and motion

| Task | Planned version | Data and annotation required | Scope |
|---|---:|---|---|
| Point Cloud Segmentation | `0.32.0` | Per-point class labels, with optional instance IDs | Planned; builds on the 3D workflow |
| Depth Estimation and Stereo Depth | `0.33.0` | Ground-truth depth maps or disparity maps (LiDAR, stereo, depth sensors), with synchronized stereo pairs and validity masks | Planned; mainly data management and validation |
| Optical Flow / Scene Flow | `0.34.0` | Dense motion fields, often synthetic or sensor-derived | Planned; mainly data management and validation |
| SLAM / Visual Odometry and 3D Reconstruction | `0.35.0` | Ground-truth trajectories (motion capture, GPS/IMU), calibrated multi-view images, and scanned reference geometry | Planned; mainly data management and validation |

#### Paired and generative image data

| Task | Planned version | Data and annotation required | Scope |
|---|---:|---|---|
| Image Restoration Pairs (Super Resolution, Denoising, Deblurring, Dehazing, Low-Light Enhancement) | `0.36.0` | Paired degraded and clean images, or low- and high-resolution images, with pair validation | Planned |
| Colorization and Inpainting | `0.37.0` | Color or complete originals, plus masks for inpainting | Planned |
| Text-to-Image, Image-to-Image, Style Transfer, and Domain Adaptation | `0.38.0` | Image-caption pairs, paired source and target images, or unpaired domain collections | Planned |

#### Domain templates

These are preconfigured project templates built on the tasks above rather than separate annotation engines.

| Domain | Typical tasks and labels |
|---|---|
| Medical imaging | Diagnosis labels, lesion boxes, organ and lesion masks, clinical reports; requires DICOM/NIfTI support and anonymization |
| Remote sensing | Land cover masks, building footprints, oriented boxes, change-detection image pairs |
| Autonomous driving | Lane markings, drivable area, traffic signs, 3D boxes, tracking |
| Agriculture | Crop and weed masks, disease labels, fruit counting |
| Industrial inspection | Defect masks and part classification |
| Retail | Product detection, shelf recognition, SKU-level labels |

### Version notes

- **`0.1.0` - Released:** Five annotation tasks (detection, oriented detection, instance segmentation, detection + segmentation, image-based 3D cuboids), eight dataset formats, teacher-model auto-labeling, 32 dataset augmentations, rebindable hotkeys, themes, safe class management, and AppImage / Windows zip / macOS DMG packages. Face detection is a class-specific use of the detection task.
- **`0.2.0` - Image Classification:** Add image-level labels, including an optional multi-label mode, with folder-per-class and CSV export.
- **`0.3.0` - Semantic Segmentation:** Add class masks that do not require individual object identities, with indexed PNG export. COCO RLE masks are already decoded to polygons (holes are lost); this task adds true mask storage so they can round trip.
- **`0.4.0` - Keypoints / Landmarks:** Add configurable keypoint schemas, visibility flags, and optional skeleton edges, with COCO keypoints export. This covers human pose, facial landmarks (5 to 468+ points), hand pose, and animal pose through different schemas, and can reuse the YOLO pose writer built for cuboids.
- **`0.5.0` - Video Object Detection:** Add video ingestion, frame navigation, timestamps, and frame-specific annotations.
- **`0.6.0` - Multi-Object Tracking:** Add track identity management and tools for maintaining IDs across frames. Interpolation and model-assisted propagation (reusing the teacher-model runner) can be added as separate capabilities.
- **`0.7.0` - 3D Object Detection (point clouds):** Add a point-cloud viewer, calibration handling, a true 3D cuboid editor, and KITTI-style export. This is a substantial feature and should not be treated as a small extension of the image-based cuboid tool.
- **`0.8.0` to `0.11.0` - Segmentation extensions:** Panoptic segmentation combines the semantic and instance workflows. Matting needs fine brush and trimap tools. Anomaly detection must handle projects where most images are normal. Crowd counting needs a fast point-placement tool.
- **`0.12.0` to `0.15.0` - Text and documents:** OCR requires polygon regions linked to transcription fields. Layout, table, and key-information tasks add structured relationships between regions.
- **`0.16.0` to `0.20.0` - Vision-language:** These tasks add text authoring, linking text to image regions, and pair management. They need review and consensus tools more than new drawing tools.
- **`0.21.0` to `0.23.0` - Faces, people, and attributes:** Treat sensitive attributes (age, gender, emotion, identity) carefully: make these task types opt-in, document intended use, and provide access controls and export redaction.
- **`0.24.0` to `0.27.0` - Scene understanding:** Add relationship editing (graph links between objects), correspondence tools across images, and CAD-aligned 6DoF pose editing.
- **`0.28.0` to `0.31.0` - Video extensions:** Add clip-level labels, a timeline editor for temporal segments, and per-frame mask propagation.
- **`0.32.0` to `0.35.0` - 3D, depth, and motion:** Ground truth usually comes from sensors rather than manual drawing, so these tasks focus on import, alignment, visualization, validation, and sparse correction.
- **`0.36.0` to `0.38.0` - Paired and generative data:** Focus on pair matching, pair validation, alignment checks, and dataset splits rather than geometric annotation.

---

## 3. Combined task: Detection + Instance Segmentation

This task is released in `0.1.0` and remains an explicit task because many model-training workflows expect both bounding boxes and instance masks.

For each labeled object, Lablee should store:

- `class_id`
- `instance_id`
- `bbox`
- `segmentation`

The bounding box can be calculated from the mask, but the user should be able to adjust it when the target export format or workflow requires it.

### Recommended annotation behavior

1. The annotator creates or imports an object instance.
2. The annotator assigns a class.
3. The annotator draws or edits the instance mask.
4. Lablee calculates the enclosing bounding box from the mask.
5. The annotator can optionally refine the box.
6. Lablee validates that the class, box, and mask belong to the same instance.

### Current behavior and a gap to check

The README describes all shapes living in one document per image, with each writer converting what it can (a polygon becomes its bounding box for YOLO detection, a box becomes a four-point polygon for YOLO segmentation). It does not say whether a Polygon and a Box drawn for the same object are linked as one instance, or whether they remain two independent shapes. If they are independent, the "avoid two unrelated annotations for the same object" goal above is still open work and should be tracked for a `0.1.x` release or `0.2.0`.

This combined mode should not be confused with semantic segmentation: instance segmentation distinguishes separate objects of the same class. Panoptic segmentation (`0.8.0`) later combines both ideas.

---

## 4. Recommended formats

Implement formats incrementally. A format should only be advertised as supported after import/export behavior has been tested with real datasets.

### 4.1 Implemented in `0.1.0`

| Format | Read | Write | Notes |
|---|---|---|---|
| YOLO detection | yes | yes | `class cx cy w h`, normalized |
| YOLO segmentation | yes | yes | `class x1 y1 ... xn yn` |
| YOLO OBB | yes | yes | `class x1 y1 ... x4 y4` |
| YOLO pose (cuboid) | yes | yes | 8 keypoints, `kpt_shape: [8, 3]` in `data.yaml` |
| Pascal VOC XML | yes | yes | `robndbox` for oriented boxes, with `polygon` and `cuboid` extensions |
| DOTA | yes | yes | pixel coordinates, four corners |
| COCO JSON | yes | yes | import matches images by file name; `rbox` and `keypoints` carry oriented boxes and cuboids; RLE masks import as boxes only |
| Lablee JSON | yes | yes | lossless sidecar, keeps shape types and model scores |

Dataset export builds `images/{train,val,test}`, `labels/{train,val,test}`, `classes.txt`, and `data.yaml`. COCO export writes `annotations/instances_<split>.json`.

**Compatibility notes:** The `robndbox`, `polygon`, `cuboid`, `rbox`, and `keypoints` carriers for oriented boxes and cuboids in VOC and COCO are Lablee-specific extensions. Other tools may ignore or reject them, so document the exact schema for each.

### 4.2 Suggested formats for planned tasks

| Task | Suggested formats |
|---|---|
| Image Classification | Folder-per-class, CSV, supported YOLO classification layout |
| Semantic Segmentation | Indexed PNG masks, COCO-compatible representations where applicable |
| Panoptic Segmentation | COCO panoptic |
| Keypoints / Landmarks | COCO keypoints (standard layout), YOLO pose |
| Video Detection / MOT | MOTChallenge-style sequences, frame-based COCO where suitable |
| Video Object Segmentation | DAVIS / YouTube-VOS-style per-frame masks |
| 3D Object Detection (point clouds) | KITTI-style labels initially; additional point-cloud formats in later releases |
| Point Cloud Segmentation | Per-point label files (SemanticKITTI-style) |
| Matting | Alpha PNG images, optional trimaps |
| Crowd Counting | Point lists (JSON or CSV), density map images |
| Anomaly / Defect Detection | COCO or YOLO for defects, folder-per-class (normal/defect), mask images |
| Text Detection / Recognition | ICDAR-style annotations, COCO-Text-style JSON |
| Document Layout / Table Structure | COCO-style layout JSON, PubTabNet-style or similar table structure formats |
| Key Information Extraction | JSON with fields linked to text regions |
| Visual Grounding / Captioning / VQA | COCO captions, JSON or JSONL phrase-region, caption, and question-answer files |
| Image / Text-Image Retrieval | CSV or JSONL pairs and relevance labels |
| Image Quality Assessment | CSV with per-image scores or rankings |
| Attribute / Expression / Identity | CSV or JSON per-image attributes, folder-per-identity |
| Re-ID | Market-1501-style naming and folder conventions |
| Scene Graph / HOI | Visual Genome-style JSON, HICO-DET-style JSON |
| Feature Matching | JSON or CSV point-pair lists |
| 6DoF Pose | BOP-style annotations |
| Action Recognition / Temporal Localization | CSV or JSON with clip labels and start/end times (ActivityNet-style) |
| Video Captioning / Video QA | JSON or JSONL per clip |
| Depth / Stereo / Optical Flow | 16-bit PNG or EXR depth and disparity maps, `.flo` flow files |
| SLAM / 3D Reconstruction | TUM-style trajectories, COLMAP-style camera and image files |
| Image Restoration / Colorization / Inpainting / Generation | Paired folders with matching filenames, CSV or JSON manifests, mask images |

**Important:** Format names often have multiple variants. Document the exact supported schema, coordinate conventions, class-index behavior, image path rules, and optional fields. Do not claim support for an entire ecosystem when only one variant is implemented.

---

## 5. Annotation platform references

These existing tools are useful references for interaction patterns, annotation workflows, and format compatibility.

| Tool | Useful areas to study | Link |
|---|---|---|
| CVAT | Bounding boxes, polygons, masks, keypoints, video annotation, tracking | https://www.cvat.ai/ |
| Roboflow Annotate | Image labeling, dataset organization, augmentation, export workflows | https://roboflow.com/annotate |
| Supervisely | Complex image/video annotation and dataset management | https://supervisely.com/ |
| Label Studio | Configurable multimodal annotation workflows | https://labelstud.io/ |
| V7 Darwin | Assisted annotation and review workflows | https://www.v7labs.com/ |
| Labelme | Lightweight polygon and shape annotation | https://github.com/wkentaro/labelme |
| LabelImg | The tool Lablee replaces; reference for familiar hotkeys and workflow | https://github.com/HumanSignal/labelImg |

These are references for product research, not dependencies that Lablee must integrate with.

---

## 6. `0.1.0` release status

The README describes `0.1.0` as a folder-based annotator rather than a project-based one: you open a folder of images, labels are written next to the images, and per-folder metadata is kept in a `labels/.lablee/` sidecar. The checklist below is the original definition of done, checked against what the README says. "Not documented" means the README does not mention it, not that it is missing.

### Original must-haves

- [ ] Create, rename, and delete an image annotation project. *Not documented. The app works per folder, so decide whether explicit projects are still a goal or the folder is the project.*
- [x] Import images and display them in a dataset browser. *Open folder or drop a folder or image. A dedicated browser or thumbnail grid is not described.*
- [x] Create, rename, and delete classes. *Merge is also supported and every label file is renumbered.*
- [x] Reorder classes. *Done in `0.1.23`: move up and down in the Classes dock (Alt+Up, Alt+Down); every label file is renumbered as a background job.*
- [x] Draw, select, move, resize, and delete bounding boxes, plus oriented boxes, polygons, and cuboids.
- [x] Assign a class to each shape. *Keys 1 to 9, and re-classing a selection in Select mode.*
- [x] Navigate between images. *A and D.*
- [x] Save annotations reliably and recover state after restarting. *Autosave, plus a lossless sidecar that restores every shape exactly.*
- [x] Show annotation counts and basic missing-annotation status. *Done in `0.1.23`: every image row shows its object count, "background" or "not labeled", and the status bar shows the count for the open image.*
- [x] Validate annotation coordinates and class references. *Done in `0.1.x`: Validate dataset (Ctrl+Shift+V) and `lablee --validate` check coordinates, class ids, degenerate shapes, duplicates, pairs, corrupt files and split leakage, with safe fixes.*
- [x] Export a documented detection format. *YOLO, COCO, VOC, and DOTA with train/val/test splits.*
- [ ] Include a small example project and test dataset. *Example teacher scripts and a mock server exist, and tests cover formats and the GUI. A bundled sample image dataset is not mentioned.*

### Original good-to-haves

- [x] Keyboard shortcuts. *All rebindable, with conflict detection and JSON import and export.*
- [x] Undo and redo.
- [x] Zoom, pan, and fit-to-image. *A minimap is not described.*
- [ ] Copy/paste annotations. *Duplicate (Ctrl+D) exists. Copy/paste is not documented.*
- [ ] Duplicate an image's annotations. *Not documented.*
- [x] Filter images by annotated / unannotated status. *Done in `0.1.23`: All, Not labeled, Labeled, With problems (from the last validation); A and D follow the filter.*
- [x] Import an existing supported annotation format. *YOLO, VOC, and DOTA files are read when a folder is opened. COCO import matches by file name.*
- [ ] Basic project statistics. *Not documented.*

### Shipped beyond the original `0.1.0` boundary

The original plan kept these out of `0.1.0`. They shipped anyway and should now be treated as supported features that need the same persistence, validation, and test coverage as the rest:

- Oriented boxes, polygon segmentation, and combined detection + segmentation.
- Teacher-model auto-labeling (local commands in a virtual environment, or remote HTTP APIs), with predictions kept with their confidence for review.
- Dataset augmentation: 32 transforms, presets, per-transform probability, live preview, and labels that follow the pixels.
- Light, dark, and system themes.

### Still out of `0.1.0`

- Point-cloud annotation and calibrated 3D boxes.
- Video annotation and tracking.
- Semantic segmentation masks. *COCO RLE masks are decoded to polygons since `0.1.x` (outer contours only); real mask storage belongs to `0.3.0`.*
- General keypoint schemas.
- Classification, text, relationship, and paired-image tasks.
- Cloud collaboration and multi-user review.

### Verification gaps to close in `0.1.x`

- Windows has not been run by the author, and the macOS build is unsigned and Apple silicon only. *A CI smoke test (`scripts/smoke-test.sh`: launch, version, validate exit codes) runs on every build since `0.1.23`; its Windows and macOS steps are non-blocking until they have been seen passing.*
- `teacher_ultralytics.py` has not been run in CI.
- Linux build, the test suites (formats, consistency, RLE, validation, scale, augmentation, model runner, GUI, UX audit), shellcheck, and AppImage launch (X11 and Wayland) are verified.

---

## 7. Data model guidance

Use a task-aware internal representation rather than storing annotations directly in one export format. `0.1.0` follows this: all shapes for an image live in one document, the lossless Lablee JSON sidecar keeps shape types and model scores, and each format writer converts what it can. Switching task therefore never loses annotations.

For a detection annotation, a minimal conceptual record is:

```json
{
 "image_id": "image_0001",
 "annotations": [
  {
   "id": "annotation_0001",
   "class_id": 0,
   "type": "bbox",
   "bbox": {
    "x": 120,
    "y": 85,
    "width": 240,
    "height": 180
   }
  }
 ]
}
```

Geometry and data types, with their status:

| Type | Purpose | Status |
|---|---|---|
| `bbox` | Axis-aligned 2D rectangle | Released |
| `rotated_bbox` | Rotated rectangle or canonical four-point polygon | Released |
| `polygon` | Instance segmentation geometry | Released |
| `cuboid` | Eight projected corners with visibility (image-based) | Released |
| `mask` | Semantic, panoptic, or matting raster geometry | Planned |
| `keypoints` | Named points and visibility states, general schemas | Planned |
| `points` | Standalone points (crowd counting, correspondences) | Planned |
| `track_id` | Persistent identity across video frames | Planned |
| `time_range` | Start and end times for temporal segments | Planned |
| `cuboid_3d` | 3D position, dimensions, and orientation | Planned |
| `pose_6dof` | 3D rotation and translation, with optional model reference | Planned |
| `text` | Transcriptions, captions, questions, and answers | Planned |
| `relation` | Typed links between annotations (scene graphs, table cells, field-value pairs) | Planned |
| `attributes` | Per-image or per-object labels and scores | Planned |
| `pair` | Linked files (restoration, stereo, retrieval, image-caption pairs) | Planned |
| `raster_layer` | Dense per-pixel or per-point data (depth, flow, alpha, point labels) | Planned |

Model-assisted predictions already carry a confidence score. Keep that score separate from reviewed, human-approved annotations so a prediction is never mistaken for ground truth in an export.

Keep image dimensions, source file references, class definitions, annotation IDs, and coordinate conventions explicit. Export adapters should convert from this internal representation to each supported dataset format.

---

## 8. Product naming and release identity

- **Application:** Lablee
- **Current version:** `0.1.0`
- **Released tasks:** 2D Object Detection, Oriented Object Detection, Instance Segmentation, Detection + Instance Segmentation, image-based 3D Cuboids
- **Domain:** Image dataset annotation, with model-assisted labeling and augmentation
- **Roadmap direction:** classification → semantic segmentation → keypoints → video → point-cloud 3D → text and documents → vision-language → attributes and identity → scene understanding → depth and motion → paired and generative data

The release number should represent implemented, tested functionality. A task should move from "planned" to "supported" only when its complete workflow - including persistence, validation, and export - is usable.
