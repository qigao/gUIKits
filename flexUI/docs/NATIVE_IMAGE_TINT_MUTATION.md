# Native typed script and binding admission

Tracks #97, #100, #414. Baseline: merged #419. Existing numeric style
mutations and bindings narrowed double to float before validating the declared
domain. A staged write could be accepted and then ignored by style computation.
Source precision is now checked against float range and UnitInterval before
narrowing. Native overrides, binding projection and BoxMutationHost share the
registry conversion.

Toad may emit the existing set_style_number mutation for image-tint-strength and
the new set_style_color record for a registered normalized RGBA property:

```
map {type:"set_style_color",target:event.target,
     property:"image-tint-color",r:0.25,g:0.5,b:1,a:0.75}
```

The initial Color admission is restricted to UnitInterval descriptors, not all
legacy CSS Color properties. Typed values are staged in the existing
generation-checked, active-application-owned Box mutation transaction.
Invalid domain, type, name and stale target reject the whole mutation batch.
Colors are stored as native Color and projected through the same registry
on style recomputation. No GPU handles, shader strings or CSS parser changes.

Existing test targets exercise source precision at both endpoints, binding
override retention/recovery, staged rollback and stale target. Real Toad
interpreter/JIT callbacks update a Box-owned ImageWidget. The headless test
observes the resolved image command and rejects a mixed valid/invalid batch.
Existing workflows execute these targets. This is a CPU transaction and
command-emission increment: explicit EffectId/target capability admission
before UI publication, GPU resource preparation, cross-scope authorization,
native Tailwind draft-stack integration and real app shader animation/pixels
remain open.
