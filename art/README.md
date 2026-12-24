# Pictures that do not come from the disc

| File | Used for | Made into |
|---|---|---|
| `logo.png`, 1774 x 887 | the title's logo and the 3DS banner | by `tools/assets/n2o_logo.py` and `tools/banner/build.py` |
| `icon.png`, 1024 x 1024 | the icon on the 3DS | 48 x 48 by `tools/assets/n2o_logo.py`, called by `n2o_3ds/Makefile` |

The project's owner supplied both on 2026-12-24. They show N2O's own logo and cover art, so the MIT licence of our code does not
cover them. To change one, replace the file and build again; for the logo, `REGION` in `n2o_logo.py` says where it lies in the file.
