# Animation format and runtime contract

Cane exports an indexed skeleton model and typed numeric buffers. A game can load the JSON document or its compact `.cane2` representation with the same atlas pages.

- [Runtime contract](runtime/RUNTIME.md) describes the model, curve tables, animation evaluation, geometry, textures and host controls.
- [Binary layout](runtime/BINARY_LAYOUT.json) defines the `CANE2IDX` magic, primitives and ordered record fields.
