%% The events' interfaces, each with what its dictionary gives; what is more than that is src/script/eventkinds.c's. The
%% members the user's events need are input.pl's, a request's ProgressEvent xhr.pl's.
area(eventkinds).

%% ---- the user's events ----

interface('UIEvent', [sourceCapabilities = field('InputDeviceCapabilities'), pseudoTarget = slot(null), initUIEvent]).
interface('InputDeviceCapabilities', [constructor, firesTouchEvents = field(boolean)]).
interface('MouseEvent', [given(region, nullable), fromElement, toElement, layerX, layerY, initMouseEvent]).
interface('WheelEvent', [
    constructor = case('Event_new'), deltaX = kept(double), deltaY = kept(double), deltaZ = field(double), deltaMode = field(ulong),
    wheelDeltaX = kept(long), wheelDeltaY = kept(long), wheelDelta, momentum = field(boolean)]).
interface('PointerEvent', [
    constructor, tiltX = field(long), tiltY = field(long), azimuthAngle = field(double), altitudeAngle = kept(double),
    tangentialPressure = field(float), twist = field(long), persistentDeviceId = field(long),
    given(coalescedEvents, list('PointerEvent')), given(predictedEvents, list('PointerEvent')), getPredictedEvents,
    getCoalescedEvents]).
interface('DragEvent', [constructor = case('Event_new'), dataTransfer = field('DataTransfer')]).
interface('KeyboardEvent', [initKeyboardEvent]).
interface('InputEvent', [
    constructor, dataTransfer = field('DataTransfer'), given(targetRanges, list('StaticRange')), getTargetRanges]).
interface('CompositionEvent', [constructor = case('Event_new'), data = field(string), initCompositionEvent]).
interface('TextEvent', [data = slot(string), initTextEvent]).
interface('ClipboardEvent', [constructor = case('Event_new'), clipboardData = field('DataTransfer')]).
interface('ClipboardChangeEvent', [constructor, types = list(string), changeId = field(any, 0)]).
interface('TouchEvent', [
    constructor = case('Event_new'), 'EventModifier', touches = same, targetTouches = same, changedTouches = same,
    given(touches, list('Touch')), given(targetTouches, list('Touch')), given(changedTouches, list('Touch'))]).
interface('Touch', [
    constructor, identifier = field(long, required), target = field('EventTarget', required), screenX = field(double),
    screenY = field(double), clientX = field(double), clientY = field(double), pageX = field(double), pageY = field(double),
    radiusX = field(double), radiusY = field(double), rotationAngle = field(double), force = field(double)]).
interface('TouchList', [length = case('NodeList_length'), item = case('NodeList_item'), iterator]).
properties('TouchList', last, nodes).
interface('GamepadEvent', [constructor = case('Event_new'), gamepad = field('Gamepad')]).
interface('DeviceMotionEvent', [
    constructor = case('Event_new'), static(requestPermission = promise), acceleration = field(made('DeviceMotionEventAcceleration')),
    accelerationIncludingGravity = field(made('DeviceMotionEventAcceleration')),
    rotationRate = field(made('DeviceMotionEventRotationRate')), interval = field(double)]).
interface('DeviceMotionEventAcceleration', [x = field(double, null), y = field(double, null), z = field(double, null)]).
interface('DeviceMotionEventRotationRate', [alpha = field(double, null), beta = field(double, null), gamma = field(double, null)]).
interface('DeviceOrientationEvent', [
    constructor = case('Event_new'), static(requestPermission = promise), alpha = field(double, null), beta = field(double, null),
    gamma = field(double, null), absolute = field(boolean)]).

%% ---- the page's own ----

interface('Document', [createEvent]).
interface('ErrorEvent', [
    constructor = case('Event_new'), message = field(string), filename = field(string), lineno = field(ulong), colno = field(ulong),
    error = field(any, undefined)]).
interface('PromiseRejectionEvent', [
    constructor = case('Event_new'), promise = field(promise, required), reason = field(any, undefined)]).
interface('SecurityPolicyViolationEvent', [
    constructor, documentURI = field(string), referrer = field(string), blockedURI = field(string), violatedDirective = field(string),
    effectiveDirective = field(string), originalPolicy = field(string),
    disposition = field(enum('SecurityPolicyViolationEventDisposition', [enforce, report])), sourceFile = field(string),
    statusCode = field(ushort), lineNumber = field(long), columnNumber = field(long), sample = field(string)]).
interface('PageTransitionEvent', [constructor = case('Event_new'), persisted = field(boolean)]).
interface('PageRevealEvent', [constructor = case('Event_new'), viewTransition = field('ViewTransition')]).
interface('PageSwapEvent', [
    constructor = case('Event_new'), viewTransition = field('ViewTransition'), activation = field('NavigationActivation')]).
interface('StorageEvent', [initStorageEvent]).
interface('MessageEvent', [ports = list('MessagePort'), userActivation = field('UserActivation'), initMessageEvent]).
interface('CloseEvent', [constructor = case('Event_new'), wasClean = field(boolean), code = field(ushort), reason = field(string)]).
interface('ToggleEvent', [
    constructor = case('Event_new'), oldState = field(string), newState = field(string), source = field('Element')]).
interface('CommandEvent', [constructor = case('Event_new'), source = field('Element'), command = field(string)]).
interface('InterestEvent', [constructor = case('Event_new'), source = field('Element')]).
interface('AnimationEvent', [
    constructor = case('Event_new'), animationName = field(string), elapsedTime = field(double), pseudoElement = field(string),
    pseudoTarget = slot(null), animation = field('Animation')]).
interface('TransitionEvent', [
    constructor = case('Event_new'), propertyName = field(string), elapsedTime = field(double), pseudoElement = field(string),
    pseudoTarget = slot(null), animation = field('Animation')]).
interface('AnimationPlaybackEvent', [
    constructor = case('Event_new'), currentTime = field(double, null), timelineTime = field(double, null)]).
interface('ContentVisibilityAutoStateChangeEvent', [constructor = case('Event_new'), skipped = field(boolean)]).
interface('MediaQueryListEvent', [constructor = case('Event_new'), media = field(string), matches = field(boolean)]).
interface('FontFaceSetLoadEvent', [constructor = case('Event_new'), fontfaces = list('FontFace')]).
interface('SnapEvent', [snapTargetBlock = slot(null), snapTargetInline = slot(null)]).
interface('CanvasPaintEvent', [constructor = case('Event_new'), changedElements = list('Element')]).
interface('ElementGeometryUpdateEvent', [constructor = case('Event_new'), elements = list('Element')]).
interface('NavigateEvent', [
    constructor = case('Event_new'), navigationType = field(enum('NavigationType', [push, replace, reload, traverse])),
    destination = field('NavigationDestination', required), canIntercept = field(boolean), userInitiated = field(boolean),
    hashChange = field(boolean), signal = field('AbortSignal', required), formData = field('FormData'),
    downloadRequest = field(nullable), info = field(any, undefined), sourceElement = field('Element'),
    hasUAVisualTransition = field(boolean)]).
interface('NavigationCurrentEntryChangeEvent', [
    constructor = case('Event_new'), navigationType = field(enum('NavigationType', [push, replace, reload, traverse]), null),
    from = field('NavigationHistoryEntry', required)]).
interface('CookieChangeEvent', [constructor = case('Event_new'), changed = list(object), deleted = list(object)]).
interface('BeforeInstallPromptEvent', [
    constructor = case('Event_new'), platforms, given(platforms, list(string)), userChoice = promise, prompt = promise]).
interface('InstallResultEvent', [constructor = case('Event_new'), result = field(enum('InstallResult', [success, aborted]), aborted)]).
interface('TextUpdateEvent', [
    constructor = case('Event_new'), updateRangeStart = field(ulong), updateRangeEnd = field(ulong), text = field(string),
    selectionStart = field(ulong), selectionEnd = field(ulong)]).
interface('TextFormatUpdateEvent', [constructor = case('Event_new'), given(textFormats, list('TextFormat')), getTextFormats]).
interface('CharacterBoundsUpdateEvent', [constructor = case('Event_new'), rangeStart = field(ulong), rangeEnd = field(ulong)]).
interface('VirtualKeyboardGeometryChangeEvent', [constructor]).
interface('WindowControlsOverlayGeometryChangeEvent', [
    constructor = case('Event_new'), titlebarAreaRect = field('DOMRect', required), visible = field(boolean, required)]).
interface('DocumentPictureInPictureEvent', [constructor = case('Event_new'), window = field('Window', required)]).
interface('PictureInPictureEvent', [
    constructor = case('Event_new'), pictureInPictureWindow = field('PictureInPictureWindow', required)]).
interface('TaskPriorityChangeEvent', [
    constructor = case('Event_new'),
    previousPriority = field(enum('TaskPriority', ['user-blocking', 'user-visible', background]), required)]).

%% ---- media, graphics, devices, payments ----

interface('TrackEvent', [constructor = case('Event_new'), track = field(union(['AudioTrack', 'TextTrack', 'VideoTrack']))]).
interface('MediaEncryptedEvent', [constructor = case('Event_new'), initDataType = field(string), initData = field('ArrayBuffer')]).
interface('MediaKeyMessageEvent', [
    constructor = case('Event_new'),
    messageType = field(enum('MediaKeyMessageType', ['license-request', 'license-renewal', 'license-release', 'individualization-request']),
                        required),
    message = field('ArrayBuffer', required)]).
interface('MediaStreamEvent', [constructor = case('Event_new'), stream = field('MediaStream')]).
interface('MediaStreamTrackEvent', [constructor = case('Event_new'), track = field('MediaStreamTrack', required)]).
interface('BlobEvent', [constructor = case('Event_new'), data = field('Blob', required), timecode = kept(double)]).
interface('AudioProcessingEvent', [
    constructor = case('Event_new'), playbackTime = field(double, required), inputBuffer = field('AudioBuffer', required),
    outputBuffer = field('AudioBuffer', required)]).
interface('OfflineAudioCompletionEvent', [constructor = case('Event_new'), renderedBuffer = field('AudioBuffer', required)]).
interface('SpeechSynthesisEvent', [
    constructor = case('Event_new'), utterance = field('SpeechSynthesisUtterance', required), charIndex = field(ulong),
    charLength = field(ulong), elapsedTime = field(float), name = field(string)]).
interface('SpeechSynthesisErrorEvent', [
    constructor = case('Event_new'),
    error = field(enum('SpeechSynthesisErrorCode', [
        canceled, interrupted, 'audio-busy', 'audio-hardware', network, 'synthesis-unavailable', 'synthesis-failed',
        'language-unavailable', 'voice-unavailable', 'text-too-long', 'invalid-argument', 'not-allowed']), required)]).
interface('SpeechRecognitionEvent', [
    constructor = case('Event_new'), resultIndex = field(ulong), results = field('SpeechRecognitionResultList', null)]).
interface('SpeechRecognitionErrorEvent', [constructor = case('Event_new'), error = field(string), message = field(string)]).
interface('WebGLContextEvent', [constructor = case('Event_new'), statusMessage = field(string)]).
interface('GPUUncapturedErrorEvent', [constructor = case('Event_new'), error = field('GPUError', required)]).
interface('SensorErrorEvent', [constructor = case('Event_new'), error = field('DOMException', required)]).
interface('MIDIConnectionEvent', [constructor = case('Event_new'), port = field('MIDIPort')]).
interface('MIDIMessageEvent', [constructor = case('Event_new'), data = field('Uint8Array')]).
interface('HIDConnectionEvent', [constructor = case('Event_new'), device = field('HIDDevice', required)]).
interface('HIDInputReportEvent', [device = slot(null), reportId = slot(0), data = slot(null)]).
interface('USBConnectionEvent', [constructor = case('Event_new'), device = field('USBDevice', required)]).
interface('PaymentRequestUpdateEvent', [constructor = case('Event_new'), updateWith]).
interface('PaymentMethodChangeEvent', [constructor = case('Event_new'), methodName = field(string), methodDetails = field(object)]).
interface('PresentationConnectionAvailableEvent', [
    constructor = case('Event_new'), connection = field('PresentationConnection', required)]).
interface('PresentationConnectionCloseEvent', [
    constructor = case('Event_new'), reason = field(enum('PresentationConnectionCloseReason', [error, closed, wentaway]), required),
    message = field(string)]).
interface('IDBVersionChangeEvent', [
    constructor = case('Event_new'), oldVersion = field(ulonglong), newVersion = field(ulonglong, null),
    dataLoss = field(enum('IDBDataLossAmount', [none, total])), dataLossMessage = slot(string)]).

%% ---- calls between pages, other realities ----

interface('RTCDTMFToneChangeEvent', [constructor = case('Event_new'), tone = field(string)]).
interface('RTCDataChannelEvent', [constructor = case('Event_new'), channel = field('RTCDataChannel', required)]).
interface('RTCErrorEvent', [constructor = case('Event_new'), error = field('RTCError', required)]).
interface('RTCPeerConnectionIceErrorEvent', [
    constructor = case('Event_new'), address = field(nullable), port = field(ushort, null), hostCandidate = field(string),
    url = field(string), errorCode = field(ushort, required), errorText = field(string)]).
interface('RTCPeerConnectionIceEvent', [constructor = case('Event_new'), candidate = field('RTCIceCandidate')]).
interface('RTCTrackEvent', [
    constructor = case('Event_new'), receiver = field('RTCRtpReceiver', required), track = field('MediaStreamTrack', required),
    streams = list('MediaStream'), transceiver = field('RTCRtpTransceiver', required)]).
interface('XRInputSourceEvent', [
    constructor = case('Event_new'), frame = field('XRFrame', required), inputSource = field('XRInputSource', required)]).
interface('XRInputSourcesChangeEvent', [
    constructor = case('Event_new'), session = field('XRSession', required), added = list('XRInputSource', required),
    removed = list('XRInputSource', required)]).
interface('XRLayerEvent', [constructor = case('Event_new'), layer = field('XRLayer', required)]).
interface('XRReferenceSpaceEvent', [
    constructor = case('Event_new'), referenceSpace = field('XRReferenceSpace', required), transform = field('XRRigidTransform')]).
interface('XRSessionEvent', [constructor = case('Event_new'), session = field('XRSession', required)]).
interface('XRVisibilityMaskChangeEvent', [
    constructor = case('Event_new'), session = field('XRSession', required), eye = field(enum('XREye', [none, left, right]), required),
    index = field(ulong, required), vertices = field(object, required), indices = field(object, required)]).
