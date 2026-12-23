%% Custom elements and shadow trees (src/script/custom.c).
area(custom).

interface('HTMLElement', [htmlconstructor, attachInternals]).
interface('Element', [attachShadow, shadowRoot, slot = reflect(string), assignedSlot]).
interface('Text', [assignedSlot = case('Element_assignedSlot')]).
interface('HTMLSlotElement', [assignedNodes, assignedElements, assign]).
interface('ShadowRoot', [
    host, mode, delegatesFocus, slotAssignment, clonable, serializable, innerHTML = case('Element_innerHTML'), handlers]).
interface('ElementInternals', [
    shadowRoot, form, willValidate, validity, validationMessage, states = same, setFormValue, setValidity, checkValidity, reportValidity]).
interface('CustomStateSet', [size, add, clear, delete, entries, forEach, has, keys, values, iterator(values)]).
interface('CustomElementRegistry', [define, get, whenDefined = promise, upgrade]).
own('Window', [customElements = same]).
interface('Event', [composedPath]).

%% an ElementInternals' form value, its validity's flags and message; a custom state set's Set
hidden([ei_value, ei_flags, ei_message, state_set]).
