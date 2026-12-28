<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# Error catalogue: parser, checker, commands, files, themes, blocks, dice and presets

Every message from the parser, checker, command layer and patch file, theme loader, block loader, dice and preset management has a fixed ID. The ID never changes and is never reused. The message tells you what happened, where, and what you can do.

| Error ID | Title |
|---|---|
| [SQN-P001](SQN-P001.md) | Unknown character |
| [SQN-P002](SQN-P002.md) | Single = or ! |
| [SQN-P003](SQN-P003.md) | Wrong kind of bracket |
| [SQN-P004](SQN-P004.md) | Digits missing after the decimal point |
| [SQN-P005](SQN-P005.md) | Number starts with a point |
| [SQN-P006](SQN-P006.md) | Number too large |
| [SQN-P007](SQN-P007.md) | Formula is empty |
| [SQN-P008](SQN-P008.md) | Unexpected comma |
| [SQN-P009](SQN-P009.md) | Closing bracket missing |
| [SQN-P010](SQN-P010.md) | Unexpected closing bracket |
| [SQN-P011](SQN-P011.md) | Formula ends too early |
| [SQN-P012](SQN-P012.md) | Operator missing |
| [SQN-P013](SQN-P013.md) | Value missing |
| [SQN-P014](SQN-P014.md) | Unknown name |
| [SQN-P015](SQN-P015.md) | Unknown function |
| [SQN-P016](SQN-P016.md) | Wrong number of arguments |
| [SQN-P017](SQN-P017.md) | Function without brackets |
| [SQN-P018](SQN-P018.md) | Formula text too long |
| [SQN-P019](SQN-P019.md) | Formula has too many parts |
| [SQN-P020](SQN-P020.md) | Formula nested too deeply |
| [SQN-P021](SQN-P021.md) | Slot reads forward |
| [SQN-P022](SQN-P022.md) | Too many different values |
| [SQN-P023](SQN-P023.md) | Too many intermediate values |
| [SQN-P024](SQN-P024.md) | Chained comparisons |
| [SQN-P025](SQN-P025.md) | Input not readable in this role |
| [SQN-P026](SQN-P026.md) | Too many operators with memory |
| [SQN-P027](SQN-P027.md) | Invalid number of slots |
| [SQN-P028](SQN-P028.md) | Role used twice |
| [SQN-P029](SQN-P029.md) | No Osc slot |
| [SQN-P030](SQN-P030.md) | Invalid pitch source |
| [SQN-P031](SQN-P031.md) | Invalid oversampling |
| [SQN-P032](SQN-P032.md) | Delay memory too large |
| [SQN-P033](SQN-P033.md) | Patch too demanding |
| [SQN-P034](SQN-P034.md) | Voice count lowered (compute load) |
| [SQN-P035](SQN-P035.md) | Note-Index cannot read this |
| [SQN-P036](SQN-P036.md) | Node inputs do not match |
| [SQN-P037](SQN-P037.md) | Node cannot be read here |
| [SQN-P038](SQN-P038.md) | Parameter morph: not the same form |
| [SQN-P039](SQN-P039.md) | Node control formula invalid |
| [SQN-P040](SQN-P040.md) | Amp does not fall after release |
| [SQN-P041](SQN-P041.md) | Fast compute rate only |
| [SQN-P042](SQN-P042.md) | Block does not fit this role |
| [SQN-P043](SQN-P043.md) | Block inside the patch invalid |
| [SQN-P044](SQN-P044.md) | Slot computes at the fast rate |
| [SQN-C001](SQN-C001.md) | Slot not found |
| [SQN-C002](SQN-C002.md) | Position out of range |
| [SQN-C003](SQN-C003.md) | Too many slots |
| [SQN-C004](SQN-C004.md) | Invalid oversampling |
| [SQN-C005](SQN-C005.md) | Option does not fit the role |
| [SQN-C006](SQN-C006.md) | Invalid pitch source |
| [SQN-C007](SQN-C007.md) | Slot reads to the right |
| [SQN-C008](SQN-C008.md) | Name too long |
| [SQN-C009](SQN-C009.md) | Invalid character in name |
| [SQN-C010](SQN-C010.md) | Value is not a number |
| [SQN-C011](SQN-C011.md) | Value out of range |
| [SQN-C012](SQN-C012.md) | No such knob or macro |
| [SQN-C013](SQN-C013.md) | Formula text too long |
| [SQN-C014](SQN-C014.md) | Constant not found |
| [SQN-C015](SQN-C015.md) | Constant not in the formula |
| [SQN-C016](SQN-C016.md) | Knob already bound |
| [SQN-C017](SQN-C017.md) | Constant already bound |
| [SQN-C018](SQN-C018.md) | Command during a change notification |
| [SQN-C019](SQN-C019.md) | Patch not valid |
| [SQN-C020](SQN-C020.md) | Command group too large |
| [SQN-C021](SQN-C021.md) | Slot is read by others |
| [SQN-C022](SQN-C022.md) | Invalid range |
| [SQN-C023](SQN-C023.md) | Range is fixed |
| [SQN-C024](SQN-C024.md) | Bound constant would be lost |
| [SQN-C025](SQN-C025.md) | Node input points to nothing |
| [SQN-C026](SQN-C026.md) | Node reads itself or a later one |
| [SQN-C027](SQN-C027.md) | Slot is read by a node |
| [SQN-C028](SQN-C028.md) | Not enough free knobs |
| [SQN-C029](SQN-C029.md) | Another version of the block in the patch |
| [SQN-C030](SQN-C030.md) | Too many blocks in the patch |
| [SQN-F001](SQN-F001.md) | File too large |
| [SQN-F002](SQN-F002.md) | Not valid JSON |
| [SQN-F003](SQN-F003.md) | Invalid characters |
| [SQN-F004](SQN-F004.md) | Nested too deeply |
| [SQN-F005](SQN-F005.md) | Too many values |
| [SQN-F006](SQN-F006.md) | Duplicate key |
| [SQN-F007](SQN-F007.md) | Number out of range |
| [SQN-F008](SQN-F008.md) | Not an SQN patch file |
| [SQN-F009](SQN-F009.md) | File version unreadable |
| [SQN-F010](SQN-F010.md) | File is newer than SQN |
| [SQN-F011](SQN-F011.md) | Formula language is newer than SQN |
| [SQN-F012](SQN-F012.md) | Entry missing |
| [SQN-F013](SQN-F013.md) | Wrong type |
| [SQN-F014](SQN-F014.md) | Invalid value |
| [SQN-F015](SQN-F015.md) | Unknown entry (warning) |
| [SQN-F016](SQN-F016.md) | Upgrade failed |
| [SQN-T001](SQN-T001.md) | Theme file unreadable |
| [SQN-T002](SQN-T002.md) | Theme format unknown |
| [SQN-T003](SQN-T003.md) | Theme entry missing |
| [SQN-T004](SQN-T004.md) | Theme value invalid |
| [SQN-T005](SQN-T005.md) | Font not available |
| [SQN-T006](SQN-T006.md) | Unknown entry in theme |
| [SQN-T007](SQN-T007.md) | Contrast too low |
| [SQN-T008](SQN-T008.md) | Built-in theme invalid |
| [SQN-B001](SQN-B001.md) | Block file unreadable |
| [SQN-B002](SQN-B002.md) | Block format unknown |
| [SQN-B003](SQN-B003.md) | Field missing or of the wrong type |
| [SQN-B004](SQN-B004.md) | Block id invalid |
| [SQN-B005](SQN-B005.md) | Argument description invalid |
| [SQN-B006](SQN-B006.md) | Formula inside the block has an error |
| [SQN-B007](SQN-B007.md) | Unknown field in the block |
| [SQN-B008](SQN-B008.md) | Tooltip missing or too long |
| [SQN-R001](SQN-R001.md) | Preset folder not available |
| [SQN-R002](SQN-R002.md) | Saving failed |
| [SQN-R003](SQN-R003.md) | Name not possible |
| [SQN-R004](SQN-R004.md) | Name already taken |
| [SQN-R005](SQN-R005.md) | Trash not possible |
| [SQN-R006](SQN-R006.md) | File changed outside |
| [SQN-R007](SQN-R007.md) | Import rejected |
| [SQN-R008](SQN-R008.md) | Too many presets in the folder |
| [SQN-R009](SQN-R009.md) | Favourites unreadable |
| [SQN-D001](SQN-D001.md) | No usable throw |
| [SQN-D002](SQN-D002.md) | No room beside the locks |
| [SQN-D003](SQN-D003.md) | Nothing to mutate |
| [SQN-D004](SQN-D004.md) | Invalid seed |
| [SQN-D005](SQN-D005.md) | Seed from another dice version |
| [SQN-M001](SQN-M001.md) | Access token missing or wrong |
| [SQN-M002](SQN-M002.md) | Request with unexpected origin refused |
| [SQN-M003](SQN-M003.md) | Request too large |
| [SQN-M004](SQN-M004.md) | Too many requests |
| [SQN-M005](SQN-M005.md) | Instance unknown or closed |
| [SQN-M006](SQN-M006.md) | Revision out of date |
| [SQN-M007](SQN-M007.md) | Plug-in does not answer |
| [SQN-M008](SQN-M008.md) | Proposal rejected or expired |
| [SQN-M009](SQN-M009.md) | Not possible right now |
| [SQN-M010](SQN-M010.md) | Preset unknown |
| [SQN-M011](SQN-M011.md) | The AI may not change this setting |
| [SQN-M012](SQN-M012.md) | Preview limit exceeded |
| [SQN-M013](SQN-M013.md) | Unknown reference entry |
| [SQN-M014](SQN-M014.md) | Limiter settings of the patch not taken over |
| [SQN-M015](SQN-M015.md) | Nothing to undo |
| [SQN-M016](SQN-M016.md) | Block unknown |
| [SQN-M017](SQN-M017.md) | Another version of this block in the patch |
| [SQN-M018](SQN-M018.md) | Audio not sent |
| [SQN-M019](SQN-M019.md) | No free knob |
| [SQN-M020](SQN-M020.md) | This number cannot become a knob |
| [SQN-M021](SQN-M021.md) | New sound of the AI not saved |
| [SQN-M022](SQN-M022.md) | Draft of the AI no longer there |
| [SQN-M023](SQN-M023.md) | Tool switched off |
