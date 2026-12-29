'use strict';
// How far the original looks, shared by the pictures and the weapon lock. No DOM or files.
// A square around the plane, half size RANGE + altitude (docs/classic-picture.md).
var RANGE = 10240; // var: other files name these again in the bundled page
var viewReach = (altitude) => RANGE + altitude;
// Outside the war zone: off the map, which does not wrap (docs/war-zone.md).
var EDGE = 32768;
var outsideZone = (x, z) => x < -EDGE || x >= EDGE || z < -EDGE || z >= EDGE;
if (typeof module !== 'undefined') module.exports = { RANGE, viewReach, EDGE, outsideZone };
