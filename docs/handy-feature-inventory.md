# galgal (Handy-App): Funktionsinventar (Stand Commit e133084, 2026-10-24)

All paths below are relative to `../galgal/`. Kotlin sources are under `<module>/src/main/kotlin/com/galgal/<pkg>/`. The newest commits are e133084 (collapsible sections, log jump marks, preview while selecting, save cloud images locally, both paths in details), e98bbb0 (album delete) and 4f2799f (albums, kids mode, default-gallery intents, trash viewer, Smart/EXIF sort).

### Navigation and app shell
- **Drawer order:** Gallery, Camera, Favorites, Albums, Maps, Folders, Folder hierarchy, People, Tags, Online folders, Videos, Trash, Kids mode (only if enabled in settings), Log. Find duplicates, Backup and Settings are pinned to the bottom. Each feature module registers its own entry (Hilt multibinding, `order` field). Files: `app/.../GalgalApp.kt`, `core-model/.../navigation/SidebarModuleEntry.kt`
- **Top bar:** folder-filter button (main gallery only), sort button (gallery, camera, favorites, folders, videos, search), search button (everywhere except settings). Triple-tapping the title opens the lucky wheel. File: `GalgalApp.kt`
- **Default gallery app:** the app takes the APP_GALLERY role and handles VIEW, `android.provider.action.REVIEW` and `com.android.camera.action.REVIEW` for `image/*` and `video/*`.
  - Known MediaStore items open in the normal viewer or player; a delta sync runs first if the item isn't in the DB yet.
  - Unknown images open in a plain full-screen "external" route.
  - Unknown videos show a toast.
  - Files: `app/.../MainActivity.kt`, `app/src/main/AndroidManifest.xml`
- **Theme:** System, Light or Dark (`ThemeMode`). Languages: English and German (`locales_config`).
- **Permissions:** READ_MEDIA_IMAGES and READ_MEDIA_VIDEO (with a rationale screen), ACCESS_MEDIA_LOCATION, INTERNET, MANAGE_MEDIA (optional, lets the editor delete a replaced original without a dialog), REQUEST_IGNORE_BATTERY_OPTIMIZATIONS.

### Gallery grid
Shared grid: `core-cache/.../MediaGrid.kt`, `MediaGridPane.kt`. Main gallery: `feature-gallery/.../GalleryScreens.kt`, `GalleryViewModel.kt`.
- **Local index:** all device photos and videos are indexed from MediaStore with a delta sync on `date_modified`, triggered by a ContentObserver, on start and on resume. Android `.trashed-*` files are never shown. Files: `core-mediastore/.../MediaStoreSyncManager.kt`, `MediaStoreScanner.kt`, `MediaStoreContentObserver.kt`
- **Cloud images in the main gallery:** photos and videos from selected online folders are mixed into the main gallery as cloud-only rows.
- **Tile badges:** video, "only in Nextcloud", and "local + backed up" (cloud with a check mark).
- **Column count:** pinch-to-zoom changes it, and the value is shared app-wide by every grid. File: `core-cache/.../PinchToZoomColumns.kt`
- **Section headers:**
  - Today, Yesterday, then one per day for the last 30 days, then one per month.
  - With name sort, letter headers instead.
  - Tapping a header collapses or expands that section.
  - Files: `MediaGrid.kt`, `ExpandableSection.kt`
- **Time-jump scrollbar on the right:**
  - Fixed year and month jump marks; year ticks have higher contrast.
  - Jumps land on the section header.
  - Optional logarithmic spacing of marks.
  - The date bubble shown while dragging was removed.
  - File: `feature-gallery/.../TimeJumpScrollbar.kt`
- **Sort modes:** Smart (default: EXIF DateTimeDigitized, else a date in the file name, else the file date), EXIF creation date, file creation date, file modification date, name (case-insensitive). The setting is app-wide. Files: `core-model/.../SortMode.kt`, `core-cache/.../SortModeTopBarAction.kt`, `core-database/.../MediaDates.kt`
- **Folder filter:** show or hide folders, local and cloud, including subfolders. It is in memory only and resets on app start. File: `core-cache/.../GalleryFolderFilter.kt`
- **Pull-to-refresh:** runs a local sync plus an immediate online-folder re-listing.
- **Stale-sync warning:** a large red dialog when the last successful sync was more than 24 h ago. It can be turned off.
- **Multiselect (long press):**
  - Actions: share (with a warning if the app wrote metadata into the file), add to album, save locally (cloud-only items), delete, and set GPS location on a map (main gallery).
  - Long-pressing while selecting previews the image full-screen and keeps the selection.
  - Back clears the selection.
  - Available in: gallery, favorites, camera, folders, folder tree, tags, people, map cluster, search, videos, album.
  - Files: `core-cache/.../MediaSelectionController.kt`, `MediaSelectionTopBar.kt`, `SetLocationUseCase.kt`
- **Thumbnails:**
  - Local tiles come from the system thumbnail cache (`MediaStoreThumbnailFetcher`).
  - Thumbnails are prefetched in the scroll direction, scaled by scroll velocity.
  - Decoding has bounded concurrency; tiles crossfade in.
  - Video frames are used as video thumbnails; GIFs and animated WebP play.
  - Files: `core-cache/.../ThumbnailPrefetch.kt`, `ThumbnailLoadScheduler.kt`, `app/.../GalgalApplication.kt`
- **Grid layout work:** header and index layout are computed off the main thread.
- **Camera entry:** shows the camera folder (default `DCIM/Camera`, configurable) with its subfolders, plus the cloud folders that sync pairs upload it to. Files: `CameraScreen.kt`, `CameraViewModel.kt`
- **Easter eggs** (`core-cache/.../EasterEggs.kt`):
  - Lucky wheel: triple-tap the title, 7 photos from the current view on the wheel, the result opens in an endless shuffled viewer with a "show in grid" button.
  - Day film: double-tap a date header to play that day as a flip-book with sepia, grain, burn holes and perforation; holding plays it in slow motion.
  - Shake pile: shaking the phone drops the tiles into a draggable pile of polaroids.

### Viewer (photos)
Files: `feature-viewer/.../ViewerScreen.kt`, `ViewerViewModel.kt`, `core-cache/.../ZoomableImage.kt`
- **Paging:** horizontal pager in grid order. Swiping hands over between the photo viewer and the video player. Neighbour pages are preloaded, and a spinner shows only after 250 ms.
- **Zoom:** pinch zoom; panning stops at the image edge; double-tap zooms around the tapped point (animated).
- **Top bar:** back, favorite (star), delete.
  - Delete for a local-only item moves it to the system trash.
  - Delete for local + cloud asks: local only, cloud only, or both.
  - Delete for cloud-only warns that it is permanent.
- **Bottom bar:**
  - Rotate left/right: lossless via the EXIF orientation flag. Cloud photos are downloaded, rotated and re-uploaded with X-OC-MTime.
  - Details.
  - Edit: photos only, local or cloud.
  - Share: local or cloud, via cache and FileProvider.
  - Add to album.
  - Save locally: cloud-only items.
- **"Show in main gallery":** when opened from favorites, map, folders and similar views, jumps to the photo in the main gallery and highlights it.
- **Opened from the trash:** the same viewer shows restore and delete permanently instead of favorite and edit.
- **Path display:** opened from duplicates, the viewer shows the file path.
- **Kids mode:** no action buttons.
- **External images:** another app's image that isn't in the DB opens in a plain full-screen view.

### Details sheet and metadata
Files: `feature-viewer/.../DetailsSheet.kt`, `ExifDetailsReader.kt`, `TagsSection.kt`, `core-preferences/.../DetailsSection.kt`
- **Collapsible sections** (expanded state is persisted): Storage, Tags, Faces, Location, OCR, EXIF.
- **Storage:** full copyable path. If the file is both local and in the cloud, both paths are shown; the cloud path starts with a cloud icon. File size is shown.
- **Tags:**
  - Colored chips with confidence %.
  - Tap opens the tag's image grid; the x removes the tag from this image.
  - Long press renames the tag everywhere (merges with an existing tag of that name) and lets you pick a color.
  - "+" adds several tags separated by `;`, with autocomplete.
- **Faces:** face bubbles; tapping one opens that person's grid.
- **Location:** mini map and coordinates. "Set/Change location" opens a map picker (tap to place a pin).
- **OCR:** recognized text with a copy button.
- **EXIF:** curated rows (date taken, date modified, resolution, camera make and model, exposure, aperture, ISO, focal length) plus every other EXIF tag in the file.
  - Cloud photos are read from the server: JPEG header only (about 70 KB via HTTP Range), other formats in full.

### Video
Files: `feature-video/.../VideoScreens.kt`, `VideoPlayerViewModel.kt`, `VideosViewModel.kt`
- **Videos entry:** a grid of all videos.
- **Player:** Media3 ExoPlayer with its built-in controller and seek bar.
  - Pinch zoom and pan of the video surface; double-tap while zoomed resets the zoom (animated).
  - Double-tap the left or right zone to seek ±5 s; press and hold for 2× speed.
  - Swiping goes to neighbouring photos and videos.
- **Bottom row:** info sheet, edit, share. Top bar: favorite, delete, add to album.
- **Trash variant:** restore and delete permanently.
- **Cloud videos:** streamed over WebDAV with an Authorization header.
  - Their thumbnail is a hidden sidecar `.thumb_<video>.jpg` stored next to the video. It is generated from a stream frame and uploaded if missing, hidden from listings, and deleted together with the video.
  - Files: `core-cache/.../NextcloudImageFetcher.kt`, `core-webdav/.../WebDavClient.kt`

### Editor
- **Photo editor** (`feature-editor/.../EditorScreen.kt`, `EditorViewModel.kt`, `BitmapEditOps.kt`, `ColorAdjustments.kt`):
  - Crop (easycrop library) and rotate left/right.
  - Adjust: brightness, contrast, saturation, plus presets Original, Warm, Cool, Vivid, B&W, Sepia. Presets and sliders combine.
  - Pen: 6 colors and a stroke-width slider.
  - Pixelate: drag a rectangle; it pixelates live while dragging.
  - Editing works on at most 3000 px.
- **Saving** (`EditorSaveUseCase.kt`, `SavingOverlay.kt`):
  - The save dialog offers "Replace original" or "Create copy" (`_edit` suffix).
  - "Replace original" writes a new file, deletes the old one, and restores the original's name and timestamps. The taken date and GPS are carried over.
  - If MediaStore rejects the folder (e.g. Download), the file goes to `Pictures/Galgal` (or `Movies/Galgal` for videos).
  - Input is blocked while saving; afterwards the saved item is shown.
- **Cloud photos:** downloaded, edited locally, then re-uploaded (replace keeps X-OC-MTime) or uploaded as an `_edit` copy. File: `core-cache/.../CloudMediaFiles.kt`
- **Video editor** (`VideoEditorScreen.kt`, `VideoEditorViewModel.kt`, `VideoExporter.kt`):
  - Trim range (at least 500 ms) and a crop rectangle with presets free, 1:1, 16:9, 9:16, 4:3, 3:4.
  - Exported with Media3 Transformer, saved as a copy or replacing the original. Local videos only.

### Search
Files: `feature-search/.../SearchScreens.kt`, `SearchViewModel.kt`. Opened only from the top-bar icon; the field is auto-focused.
- **Text search:** OCR text through FTS4 (`image_fts`, per-term column filter, input escaped), tags through the tag tables, person names through `FaceInstanceDao.findImageIdsByPersonName`.
- **Filters:** Faces and Tags chips include or exclude those sources. Single date or date range picker.
- Location search was removed (commit 8514c98).
- Results are a grid with multiselect and sort.

### Map
Files: `feature-map/.../MapScreens.kt`, `MapViewModel.kt`
- osmdroid OpenStreetMap with custom circular thumbnail markers that cluster in screen space (stacks split apart as you zoom).
- Tapping a cluster opens its grid (multiselect available).
- **Zoom-out limits:** at most the world height fits the screen, and you can't pan past the world edge. The viewport is restored when you come back from the viewer.
- **Location permission:** the map asks for ACCESS_MEDIA_LOCATION; once granted, a one-off full rescan backfills GPS.
- **Network problems:** a hint appears if tiles are blocked by a system network policy (TCP reachability check). osmdroid's own broken network check is overridden.
- **Drawer:** swipe is disabled on the map.
- **Cloud photos:** they appear on the map through `CloudGpsWorker` (setting) or the analysis download.

### People (faces)
Files: `feature-facetag/.../FacetagScreens.kt`, `PeopleViewModel.kt`, `ClusteringUseCase.kt`, `FaceThumbnailStore.kt`
- A grid of face clusters showing only the face crop. Unnamed clusters show as "Unknown #n".
- Tap opens the cluster's images (also reachable through `PersonRoutes` from the details sheet).
- Rename a person; giving the same name as another person merges the clusters, with a warning before confirming.
- Multiselect is available; orphaned clusters are cleaned up (`OrphanFaceClusterCleaner`).

### Auto-tagging and the Tags view
- **Tags entry** (`TagScreens.kt`, `TagsViewModel.kt`):
  - A list of tag bubbles, most used first, each with preview images.
  - Tap opens the tag's grid with a folder filter and a minimum-probability slider (both in memory only).
  - Tags have per-tag colors and per-image confidence.
- **Manual tags:** added from the details sheet (source MANUAL, `TagSource`).

### Background analysis pipeline (faces, tags, OCR)
- **Steps:** face detection → embedding → clustering → classification → OCR. File: `feature-facetag/.../FacetagWorker.kt`
- **Triggering** (`FacetagScheduler.kt`):
  - The pipeline runs after every MediaStore sync, as a WorkManager one-off job with KEEP.
  - Two separate jobs: local (no network constraint unless "only on Wi-Fi" is set) and cloud (always on Wi-Fi/unmetered, only for online folders whose per-folder ML switch is on).
  - Optional "only while charging" and "only on Wi-Fi" switches.
- **Errors:** an error on one image doesn't stop the batch.
- **Cloud GPS:** cloud photos also get their GPS read during analysis.
- **Recognition log screen:** drawer "Log". Tapping an entry opens its image. Files: `FacetagLogScreen.kt`, table `facetag_log`

### ML models and libraries

| Purpose | Library | Model | Details | File |
|---|---|---|---|---|
| Face detection | ML Kit Face Detection 16.1.7 (bundled) | built into the library | ACCURATE mode, no landmarks or classification | `FaceDetectionStep.kt` |
| Face embeddings | TensorFlow Lite 2.17.0 | `facenet.tflite` (~23.7 MB, Apache 2.0, from shubham0204's FaceNet Android repo) | 160×160 input, 128-dim vector; cosine-similarity clustering against cluster representatives, threshold 0.6 | `FaceEmbeddingStep.kt`, `ClusteringUseCase.kt` |
| Classifier (auto-tags) | MediaPipe Tasks Vision 1.0.0 `ImageClassifier` | `efficientnet_lite0.tflite` (~18.6 MB, default, fast) or `efficientnet_lite2.tflite` (~24.3 MB, more accurate) | max 5 results | `ImageClassificationStep.kt` |
| OCR | ML Kit Text Recognition v2 16.0.1 | bundled Latin model, no download | — | `OcrStep.kt` |

- All three model files sit in `feature-facetag/src/main/assets/`.
- Each step can be switched to "Off" or a model in settings. File: `core-preferences/.../MlModelOptions.kt`
- MobileFaceNet was researched as a smaller alternative but is not bundled.

### OCR
- Text is stored in `images.ocrText` and in the FTS column `image_fts.ocrText`.
- Shown and copyable in the details sheet; searchable; can be written into the file's XMP.

### Albums
Files: `feature-gallery/.../AlbumsScreen.kt`, `AlbumsViewModel.kt`, `AlbumExporter.kt`, `core-cache/.../AddToAlbum.kt`
- **Layout:** a circle per album, like People. Tap opens the album inline. Images are only linked, never copied.
- **Add to album:** from the viewer, the player or the selection bar. The last used album is preselected; you can create a new album inline.
- **Album detail:** remove from album, rename album.
- **Long press:**
  - Export by copying into a folder (subfolder named after the album) or saving as a ZIP (stored, not compressed), via SAF with progress. Cloud items are downloaded temporarily.
  - Delete only the album, or the album together with its files (goes through the normal local/cloud delete dialogs).

### Folders and folder tree
- **Folders:** a list of folders with a cover thumbnail, name and count. Pinch toggles between list and tile view; tap opens the folder's grid. File: `FoldersScreen.kt`
- **Folder hierarchy:** an expandable local tree; the expanded state survives recomposition. Files: `FoldersTreeScreen.kt`, `core-cache/.../FolderTree.kt`, `LocalFolderTree.kt`
- **Folder exclusion (settings):** a tree with checkboxes. Excluding a folder includes all its subfolders and hides it from display and from recognition. Files: `core-database/.../FolderExclusionRepository.kt`, table `folder_exclusions`
- **Hide hidden folders:** dot-folders are hidden in the folder views and the online tree (default on). File: `core-preferences/.../HiddenFolders.kt`

### Favorites
- The star in the viewer and player sets `isFavorite`.
- The Favorites entry is a grid with multiselect, including "remove from favorites".
- When a sync-pair link merges a cloud row into its local row, the star moves to the merged entry.
- Files: `FavoritesScreen.kt`, `FavoritesViewModel.kt`

### Trash
Files: `feature-trash/.../TrashScreen.kt`, `TrashViewModel.kt`, `TrashRetentionWorker.kt`, `core-cache/.../TrashUseCase.kt`, `MediaStoreTrashRequester.kt`
- Uses the Android system trash (`MediaStore.createTrashRequest` and its system consent dialog, launched by `MainActivity`). Trashed items are therefore also hidden in other gallery apps.
- Items disappear only after the user consents.
- The trash grid is sorted by `trashedAt`. It offers multiselect restore and delete permanently. Tapping an item opens the normal viewer or player in trash mode.
- A daily `TrashRetentionWorker` removes rows older than 30 days, matching Android's own limit. The retention setting was removed.

### Duplicates
Files: `feature-backup/.../DuplicateFinder.kt`, `DuplicatesScreen.kt`, `DuplicatesViewModel.kt`. Drawer entry "Find duplicates" sits above Backup.
- **Hashing:** a 64-bit dHash (9×8 grayscale) stored in `images.perceptualHash` (DB v18). Only new photos are hashed, with progress shown.
- **Matching:** at most 5 bits of Hamming distance and the same aspect ratio. Flat (near-uniform) images are ignored.
- **Cloud photos:** hashed from the cached thumbnail, or from a 128 px server preview. This respects the "Nextcloud only on Wi-Fi" setting and stops at the first network error (retried next run).
- **What is skipped:** excluded and hidden folders. Sync-pair copies are merged into their local row instead of being reported. The old name+size twin heuristic was dropped.
- **Results:** groups with the most copies first; the best copy (highest resolution, then file size) is starred.
- Tapping opens the viewer with the path shown. Results refresh on return and with pull-to-refresh.

### Online folders (Nextcloud)
Files: `feature-nextcloud/.../NextcloudScreens.kt`, `NextcloudViewModel.kt`, `NextcloudViewerScreen.kt`, `NextcloudLoginFlow.kt`, `core-webdav/.../WebDavClient.kt`, `OnlineFolderRepository.kt`
- **Login (Login Flow v2, plain OkHttp, no Nextcloud library or JitPack):**
  1. POST `{server}/index.php/login/v2` returns `poll.token`, `poll.endpoint` and a `login` URL.
  2. The user finishes the login in a browser.
  3. The app polls the endpoint with `token` (HTTP 404 means not done yet) until it gets `server`, `loginName` and `appPassword`.
  - Only one account is supported. Disconnect is in settings.
- **WebDAV:**
  - Base URL `remote.php/dav/files/{loginName}/…` with Basic auth using the app password.
  - PROPFIND with `Depth: 1`, asking for `resourcetype`, `getcontentlength`, `getcontenttype`, `getlastmodified`.
  - GET for full downloads; GET with `Range: bytes=0-N` for EXIF headers; PUT for uploads; MKCOL created segment by segment (405 counts as success); DELETE (404 is tolerated).
- **Thumbnail API:** `index.php/core/preview.png?file=…&x=&y=&a=1` (keeps aspect ratio, server applies EXIF rotation). Only the duplicate finder uses it (128 px).
- **Grid thumbnails for cloud items:** the full file is downloaded and downscaled to 400 px JPEG at quality 75, with EXIF rotation applied manually. If "Store thumbnails permanently" is on, they are kept in `filesDir/online_thumbnails/`. The viewer always loads the full file fresh (separate Coil cache key). File: `core-cache/.../NextcloudImageFetcher.kt`
- **X-OC-MTime:** sent on re-uploads after rotate or edit of cloud images, so the original modification date is kept.
- **Trash behavior:**
  - The app keeps no trash of its own for cloud files: a plain WebDAV DELETE puts them in Nextcloud's server-side trash, and the app relies on that.
  - Delete dialogs: cloud-only items get a "delete permanently" warning; items that are local + cloud offer local only (system trash), cloud only, or both.
  - Deleting a video also deletes its thumbnail sidecar.
- **Online folders sidebar:**
  - An expandable WebDAV tree: expand on the left of a row, open on the right.
  - Leaf folders show the shared grid built from listing data (no DB rows).
  - Full-screen viewer with zoom, share and delete; cloud videos stream.
- **Folders in the main gallery:** online folders selected in settings (with subfolders) become `images` rows with `hasLocalCopy = false`.
  - They are re-listed live on gallery open and resume (at most every 10 min), when the selection changes, and on pull-to-refresh.
  - Only one re-listing runs at a time. A row is removed only if it was missing from two listings in a row, and a failed listing deletes nothing.
  - Supported formats: jpg, jpeg, png, gif, webp, heic, heif and mp4, mov, m4v, mkv, webm, 3gp.
- **Per-folder ML switch:** on each selected folder. Changing it on a parent cascades to all subfolders. New folders start with ML off.
- **Background jobs:**
  - Thumbnail prefetch every 6 h (`OnlineThumbnailPrefetchWorker`).
  - Cloud GPS every 6 h (`CloudGpsWorker`: JPEG reads only the first 70 KB, other formats download in full).
  - Both honor "Nextcloud only on Wi-Fi" (default on) and "only while charging".
- **Save locally:** downloads cloud-only images into a SAF folder, either the default one or one picked each time. File: `core-cache/.../CloudDownload.kt`

### Backup / folder sync
The former standalone app "bakbak" was merged back in. Files: `feature-backup/.../PairListScreen.kt`, `PairEditDialog.kt`, `PairListViewModel.kt`, `FolderSyncWorker.kt`, `FolderSyncScheduler.kt`, `ChargingSyncReceiver.kt`, `SyncPairLinker.kt`, `BackupSettingsDialog.kt`, `SyncLogDialog.kt`
- **Folder pairs:** one local SAF folder to one Nextcloud target folder, managed with a "+" button.
  - Per-pair options: include subfolders, Wi-Fi only, exclude hidden files and folders, excluded file extensions (`;`-separated).
  - The remote folder picker can create a new folder. Each pair shows when it was last synced.
- **Sync direction:** local → cloud only, all file types. Files are deduplicated by `folder_sync_files` (skip unchanged) and by SHA-256 in `backup_uploads` (never upload the same content twice across pairs).
- **Scheduling:** one periodic WorkManager job per pair.
  - The interval is 1–168 h (default 24).
  - Battery modes: only while charging, above 80%, above 50%, always.
  - Plugging in the charger with more than 50% battery triggers an immediate sync (`ACTION_POWER_CONNECTED` receiver).
  - There is a shortcut to the battery-optimization settings.
- **Sync log dialog:** shows file, remote path, time, and success or error.
- **Linking:** `SyncPairLinker` merges a local photo with the cloud copy that its sync pair uploaded (only files recorded by a pair), so the gallery shows one local+cloud entry. It retries retroactively.
- **Not connected:** a banner appears when Nextcloud isn't connected.

### Metadata writing
File: `feature-settings/.../MetadataWriteUseCase.kt`
- Manual only: the "Write to metadata now" button in settings, with a confirmation.
- Three category toggles: tags, faces (person names), OCR. All are off by default.
- Writes a raw XMP packet with a custom `galgal` namespace via `ExifInterface.TAG_XMP` (JPEG, PNG, WebP).
- Keeps the file date (MediaStore `DATE_MODIFIED` and a best-effort mtime) and sets `metadataWrittenAt`.
- Shows a result count (written, failed, skipped). Unwritable files don't stop the batch.
- Sharing a file that has written metadata shows a warning first.

### Kids mode
Files: `core-cache/.../KidsMode.kt`, `MainActivity.kt`, `GalgalApp.kt`
- Enabled in settings; it then appears as a drawer entry. A hint dialog explains how to unpin, then the app starts screen pinning (`startLockTask`).
- Only the gallery as currently filtered can be viewed: no top bar or menu, no drawer swipe, no selection, and no viewer or player actions. Back is disabled at the home screen.
- Kids mode ends when the app is unpinned, or if pinning didn't start within 30 s (with a toast). It survives rotation.

### Sharing and export
- **Share** from the viewer, player, Nextcloud viewer and selection bar. Cloud files go through a cache plus `FileProvider` (`${applicationId}.shareprovider`). File: `core-cache/.../MediaSharer.kt`
- **Other exports:** album export (folder or ZIP) and save locally, both described above.

### Settings
Files: `feature-settings/.../SettingsScreens.kt`, `SettingsViewModel.kt`, `CameraFolderSetting.kt`, `CloudDownloadFolderSetting.kt`. All sections are collapsible and start collapsed.
1. **Appearance:** theme (System/Light/Dark), logarithmic jump marks, kids mode.
2. **Folders:**
   - Camera folder (hierarchical picker).
   - Download folder for cloud images ("Ask every time" or a SAF folder).
   - Hide hidden folders; warn about stale sync.
3. **Analysis:** model choice or Off for face recognition, auto-tagging and OCR (each with an info text); analysis only while charging / only on Wi-Fi; read GPS of cloud images.
4. **Nextcloud:** account status and disconnect; Nextcloud only while charging / only on Wi-Fi.
5. **Online folders:** WebDAV folder-selection tree with the per-folder ML switch; store thumbnails permanently; clear thumbnail cache; background thumbnail preload.
6. **Folder exclusion:** local folder tree.
7. **Storage:** size of the DB and of thumbnails, with refresh.
8. **Metadata:** the three toggles and the "write now" button.
- Backup settings (interval, battery mode) live in the Backup screen's settings dialog.

### How settings are stored
- **App settings:** Jetpack DataStore Preferences, file `app_settings`. File: `core-preferences/.../AppPreferencesRepository.kt`
  - `sync_interval_hours`, `battery_sync_mode`, `gallery_column_count`
  - `face_recognition_model`, `auto_tagging_model`, `ocr_model`
  - `media_location_backfill_done`, `online_folder_thumbnail_cache_enabled`, `online_folder_prefetch_enabled`
  - `camera_folder`, `hide_hidden_folders`, `last_successful_sync_at`, `sync_warning_enabled`
  - `facetag_only_charging`, `facetag_only_wifi`, `nextcloud_only_wifi`, `nextcloud_only_charging`, `cloud_gps_enabled`
  - `metadata_write_{tags,faces,ocr}_enabled`
  - `sort_mode` (ordinal), `theme_mode` (ordinal)
  - `last_album_id`, `kids_mode_enabled`, `logarithmic_jump_marks`, `cloud_download_folder` (SAF tree URI)
  - `details_*_expanded` (details-sheet sections)
- **MediaStore sync state:** a second DataStore file, `media_store_sync` (last scan time and similar). File: `core-mediastore/.../MediaStoreModule.kt`
- **Nextcloud credentials** (server URL, loginName, appPassword): `EncryptedSharedPreferences` named `nextcloud_account` (AES256-SIV keys, AES256-GCM values, Android Keystore). File: `core-preferences/.../NextcloudAccountRepository.kt`
- **In memory only:** the gallery folder filter, the tag-view filters, and collapsed grid sections (saveable state only).

### Room database
`galgal.db`, version 19, defined in `core-database/.../GalgalDatabase.kt`; migrations in `Migrations.kt`.

| Table | Key columns |
|---|---|
| `images` | PK `id`; `mediaStoreUri` (unique; `content://` or `nextcloud://<account><path>`); `nextcloudRemotePath`, `accountId`; `takenAt`, `addedAt`, `width`, `height`; `latitude`, `longitude`; `isFavorite`, `isTrashed`, `trashedAt`; `folderPath`, `isExcludedFolder`; `mediaType`, `durationMs`; `ocrText`; `hasLocalCopy`, `hasCloudCopy`, `localThumbnailPath`; `facetagProcessedAt`, `gpsCheckedAt`, `metadataWrittenAt`; `dateModifiedSeconds`, `displayName`, `fileSizeBytes`; `perceptualHash`; `exifDigitizedAt`, `smartDateAt`. Indexed on the URI, folder, trash, favorite, type and each sort column. |
| `face_clusters` | `id`, `representativeThumbnailUri`, `personName`, `createdAt`, `embeddingVersion`, `appVersionAtDetection`, `representativeEmbedding` (BLOB) |
| `face_instances` | `id`, `imageId` (FK, cascade), `faceClusterId` (FK, set null), bounding box x/y/w/h, `confidence`, `embeddingVector` (BLOB) |
| `tags` | `id`, `name` (unique), `source` (`TagSource`), `confidence`, `appVersionAtTagging`, `color` |
| `image_tag_cross_ref` | `imageId`, `tagId` (both FK, cascade), optional bounding box, per-image `confidence` |
| `image_fts` (FTS4) | `rowid`, `tagNames`, `placeNames`, `ocrText` |
| `folder_exclusions` | `folderPath` (PK), `includeSubfolders` |
| `facetag_log` | `id`, `timestampMillis`, `message`, `imageId` |
| `online_folder_selections` | PK (`accountId`, `folderPath`), `includeSubfolders`, `mlProcessingEnabled` |
| `online_folder_ml_overrides` | PK (`accountId`, `folderPath`), `mlProcessingEnabled` |
| `folder_sync_pairs` | `id`, `localFolderUri`, `remoteFolder`, `includeSubfolders`, `wifiOnly`, `createdAt`, `excludedExtensions`, `excludeHiddenItems`, `lastSyncedAt` |
| `folder_sync_files` | `documentUri` (PK), `pairId`, `lastModified`, `size`, `contentHash`, `remotePath`, `syncedAt` |
| `backup_uploads` | `contentHash` (PK, SHA-256), `remotePath`, `uploadedAt` |
| `sync_log` | `id`, `fileName`, `remotePath`, `timestamp`, `success`, `message` |
| `albums` | `id`, `name`, `createdAt` |
| `album_images` | `albumId`, `imageId` (both FK, cascade), `addedAt` |

### Other notes
- **WorkManager jobs:** FacetagWorker (local and cloud), FolderSyncWorker (per pair), TrashRetentionWorker (daily), CloudGpsWorker (6 h), OnlineThumbnailPrefetchWorker (6 h). They use HiltWorkerFactory; the default initializer is removed. File: `app/.../GalgalApplication.kt`
- **Where the docs are outdated:**
  - Location search was removed.
  - The trash retention setting was removed; the system trash is used.
  - Backup was removed, split out as "bakbak", then merged back as folder-sync pairs.
  - The Nextcloud preview API is used only by the duplicate finder.
  - Rotation for local files not created by the app can fail silently on Android 10+ (`RecoverableSecurityException` is not handled, per the KDoc in `PhotoRotationUseCase.kt`).
- **License:** GPLv3.