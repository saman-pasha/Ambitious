typedef struct big { char lang[9]; char val[24][72]; char ext[8][257]; int n; } big;
void use(big *b);
void copies(big *t) {
    big m = *t;
    use(&m);
    *t = m;
}
