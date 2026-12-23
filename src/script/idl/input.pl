%% The user's events, forms and their validity, focus (src/script/input.c).
area(input).

mixin('EventModifier', [
    ctrlKey = field(boolean), shiftKey = field(boolean), altKey = field(boolean), metaKey = field(boolean), getModifierState]).
interface('UIEvent', [constructor = case('Event_new'), view = field('Window'), detail = field(long), which]).
interface('MouseEvent', [
    constructor = case('Event_new'), 'EventModifier', screenX = kept(double), screenY = kept(double), clientX = kept(double),
    clientY = kept(double), button = field(short), buttons = field(ushort), relatedTarget = field('EventTarget'),
    pageX = case('MouseEvent_clientX'), pageY = case('MouseEvent_clientY'), x = case('MouseEvent_clientX'),
    y = case('MouseEvent_clientY'), offsetX, offsetY, movementX = field(double), movementY = field(double)]).
interface('PointerEvent', [
    constructor = case('Event_new'), pointerId = field(long), width = field(double, 1), height = field(double, 1),
    pressure = field(float), pointerType = field(string), isPrimary = field(boolean)]).
interface('KeyboardEvent', [
    constructor = case('Event_new'), 'EventModifier', key = field(string), code = field(string), location = field(ulong),
    repeat = field(boolean), isComposing = field(boolean), charCode = field(ulong), keyCode = field(ulong)]).
interface('FocusEvent', [constructor = case('Event_new'), relatedTarget = field('EventTarget')]).
interface('InputEvent', [
    constructor = case('Event_new'), data = field(nullable), isComposing = field(boolean), inputType = field(string)]).
interface('SubmitEvent', [constructor = case('Event_new'), submitter = field('HTMLElement')]).
interface('FormDataEvent', [constructor = case('Event_new'), formData = field('FormData', required)]).
interface('PopStateEvent', [constructor = case('Event_new'), state = field(any), hasUAVisualTransition = field(boolean)]).
interface('HashChangeEvent', [constructor = case('Event_new'), oldURL = field(string), newURL = field(string)]).
interface('BeforeUnloadEvent', [returnValue]).

interface('Document', [
    characterSet, charset = case('Document_characterSet'), inputEncoding = case('Document_characterSet'), compatMode, hasFocus]).

mixin('Validity', [willValidate, validity = same, validationMessage, checkValidity, reportValidity, setCustomValidity]).
interface('HTMLButtonElement', ['Validity']).
interface('HTMLFieldSetElement', ['Validity']).
interface('HTMLInputElement', ['Validity']).
interface('HTMLObjectElement', ['Validity']).
interface('HTMLOutputElement', ['Validity']).
interface('HTMLSelectElement', ['Validity']).
interface('HTMLTextAreaElement', ['Validity']).
interface('HTMLFormElement', [submit, requestSubmit, reset, checkValidity, reportValidity]).
interface('ValidityState', [
    valueMissing, typeMismatch, patternMismatch, tooLong, tooShort, rangeUnderflow, rangeOverflow, stepMismatch, badInput,
    customError, valid]).
interface('FormData', [constructor, append, set, get, getAll, has, delete, entries, keys, values, forEach, iterator(entries)]).

%% setCustomValidity's message; a click whose point is found when it is first read: its number and its element
hidden([custom, point]).
