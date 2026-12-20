/* pair, divider, low/high AUDF, phase; mirrored to both pairs.
 * Phase12 covers the completed filter-capture marker across STIMER. */
static const unsigned anchors[][5]={
 {1,0,0,1,0}, {1,0,255,7,1}, {1,1,7,7,11}, {1,1,255,7,1}, {1,1,7,7,12}
};
