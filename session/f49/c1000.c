typedef struct big { char text[1000]; } big;
void use(big *b);
void copies(big *t) {
    big m = *t;
    use(&m);
    *t = m;
}
