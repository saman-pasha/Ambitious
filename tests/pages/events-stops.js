// a script the page asks for twice (tests/pages/events-stops.html): the parser's own, and a deferred one
console.log(document.currentScript.id);
Promise.reject('of the ' + document.currentScript.id + ' script');
