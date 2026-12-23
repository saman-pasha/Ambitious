# 12bm: forms, dialogs, visible text, scrolling, cookies

Needs 12at's item 1 (the interface table) on `main`: read the head of its header, then add your members there. `tests/chromium.idl` has every
interface, member, length and flag. You own `HTMLFormElement`, `HTMLInputElement`, `HTMLTextAreaElement`, `HTMLSelectElement`, `HTMLOptionElement`,
`HTMLOptGroupElement`, `HTMLOptionsCollection`, `HTMLFormControlsCollection`, `RadioNodeList`, `HTMLButtonElement`, `HTMLLabelElement`,
`HTMLFieldSetElement`, `HTMLLegendElement`, `HTMLOutputElement`, `HTMLDataListElement`, `HTMLDialogElement`, the popover members, `innerText` and `outerText`, every
scrolling member and `document.cookie`. In order of value:

1. **`select` and `option`**: `selectedIndex`, `value` (read and set), `selectedOptions`, `type`, `length` (set too), `size`, `multiple`, `add`, `remove`, `item`, `namedItem`, the options collection's
   own setters; `option`'s `selected` (its dirtiness, HTML's selectedness setting algorithm and the reset), `defaultSelected`, `text`, `label`, `value`, `index`,
   `form`, `new Option()`; what is drawn follows (the shown option, the list box's rows).
2. **`input` and `textarea`**: `value`'s modes by `type` and each type's sanitisation, `defaultValue`, `checked` and `indeterminate`, radio groups, `valueAsNumber`,
   `valueAsDate`, `stepUp`, `stepDown`, `selectionStart`, `selectionEnd`, `selectionDirection`, `setSelectionRange`, `setRangeText`, `select()` with its event, `files`, `list`, `labels`, `form`, a type
   changed by a script, `textLength`, the submit members (`formAction`, ...).
3. **`form`**: `elements` (named and by index, `RadioNodeList` and its `value`), `length`, `action`, `method`, `enctype`, `noValidate`, `requestSubmit()`, `reset()`, `submit()`, `form` attributes across the
   tree, past names; `label.control`, `label.form`, `fieldset.elements`; the cascade's `:valid`, `:invalid`, `:user-valid`, `:user-invalid`, `:in-range`, `:out-of-range`,
   `:indeterminate`, `:default`, `:placeholder-shown`, `:checked` for scripts and style alike (docs/limitations.md says the first four hold of nothing).
4. **`dialog` and popover**: `show`, `showModal` (the top layer, `::backdrop`, the rest inert, focus moved and given back), `close`, `requestClose`, `returnValue`, `open`, `closedBy`, `cancel` and `close`
   events, `<form method=dialog>`; `showPopover`, `hidePopover`, `togglePopover`, `popovertarget` buttons, `command` and `commandfor`, `beforetoggle` and `toggle`, light dismiss, `:popover-open`,
   `:modal`; the user agent's styles; layout and paint put the top layer above everything, in its order.
5. **`innerText` and `outerText`** as rendered (HTML's algorithm over the layout: hidden parts, blocks' line breaks, tables' tabs, white
   space, `text-transform`); today `innerText` is `textContent`.
6. **Scrolling**: `scrollTop`, `scrollLeft` (set), `scrollWidth`, `scrollHeight`, `scrollTo`, `scrollBy`, `scroll`, `scrollIntoView` (block, inline, nearest, `scroll-margin`, `scroll-padding`), the window's own,
   `scrollX`, `document.scrollingElement`, `scroll` and `scrollend` events, `focus({ preventScroll })`; a render after them shows the scrolled boxes, sticky ones too,
   as the frames' scrolled render already does; `scroll-snap` if time allows.
7. **`document.cookie`** over the loader's jar (RFC 6265bis: `HttpOnly` unseen, `Secure`, `SameSite`, `Path`, `Domain`, expiry; `file:` pages as Chromium has
   them), `navigator.cookieEnabled`.

Gates: a page an area with Chromium's console, again with a collection at every chance; pictures (`shot.js`) of what changes the
drawing: a select after `selectedIndex`, a modal dialog with its backdrop, a popover over a stacking context, scrolled boxes; React's
controlled inputs and selects and jQuery's `.val()` from npm (in the scratchpad only).
