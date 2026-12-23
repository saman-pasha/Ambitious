// an external script's import() is resolved against its own URL
waits.push(import('./at/of-a-file.mjs').then((m) => say('file', m.default)));
