# Models of the tactical FPS

All from [poly.pizza](https://poly.pizza), downloaded on 2026-12-20 and 21. Page of
each: `https://poly.pizza/m/<id>`.

Three of them are **CC-BY 3.0**: a game shipping them must show their author,
title and licence. The others are CC0: nothing is owed.

| File | Title, author | Id | Licence | Scale |
|---|---|---|---|---|
| `swat.glb` | SWAT, Quaternius | `Btfn3G5Xv4` | CC0 | 98 |
| `punk.glb` | Punk, Quaternius | `BTALZymknF` | CC0 | 98 |
| `hoodie.glb` | Hoodie Character, Quaternius | `gKLBoRsyKe` | CC0 | 98 |
| `worker.glb` | Worker, Quaternius | `Yg2bQZO6Hj` | CC0 | 98 |
| `fps_arms.glb` | Fps Rig, J-Toastie | `uxko5LkGia` | **CC-BY 3.0** | to tune |
| `rifle_west.glb` | Assault Rifle West, Pichuliru | `ss1nz3gJnx` | CC0 | 100 |
| `holographic.glb` | Holographic, Pichuliru | `UHEJDoCrcf` | CC0 | 100 |
| `assault_rifle.glb` | Assault Rifle, Quaternius | `Bgvuu4CUMV` | CC0 | 16 |
| `ak47.glb` | Assault Rifle, Quaternius | `K2lXTYFSLC` | CC0 | 16 |
| `bullpup.glb` | Bullpup, Quaternius | `iKAlIbHUFD` | CC0 | 14 |
| `smg.glb` | Submachine Gun, Quaternius | `7ehatxr7FY` | CC0 | 17 |
| `smg_compact.glb` | Submachine Gun, Quaternius | `nsP3JukU73` | CC0 | 15 |
| `shotgun.glb` | Shotgun, Quaternius | `ZmPTnh7njL` | CC0 | 17 |
| `sniper.glb` | Sniper Rifle, Quaternius | `i65hEldsw6` | CC0 | 17 |
| `pistol.glb` | Pistol, Quaternius | `Jyn9qex4ba` | CC0 | 12 |
| `knife.glb` | Knife, Quaternius | `N9bfPFP1hr` | CC0 | 19 |
| `grenade.glb` | Hand Grenade, CreativeTrio | `YWhHlmKOtx` | CC0 | 47 |
| `c4.glb` | C4, J-Toastie | `sDrFzJlbxy` | **CC-BY 3.0** | 38 |
| `camera.glb` | Security Camera, J-Toastie | `a6J7IDufQP` | **CC-BY 3.0** | 7.5 |
| `shield.glb` | Police Shield, CreativeTrio | `BnPGALOLoK` | CC0 | 44 |
| `desk.glb` | Desk, Quaternius | `V86Go2rlnq` | CC0 | 85 |
| `office_chair.glb` | Office Chair, Quaternius | `UfKvrZBK6C` | CC0 | 100 |
| `bookcase.glb` | Bookcase with Books, Quaternius | `tACDGJ4CGW` | CC0 | 60 |
| `sofa.glb` | Sofa, Quaternius | `X5kQPKzAWp` | CC0 | 60 |
| `drawer.glb` | Drawer, Quaternius | `8xZQEZL2w3` | CC0 | 45 |
| `crate.glb` | Crate, Quaternius | `3OEFd1AWfa` | CC0 | 500 |
| `door.glb` | Door, Quaternius | `a948jjnuaL` | CC0 | 65 |

Scale: what `MeshRenderer::scale` should be for a believable size in
centimetres, worked out from each model's dimensions. In the game so far:
`punk.glb`, `hoodie.glb`, `worker.glb`, `pistol.glb`, and those below.

`make_player.py` makes `player.glb`, and `held_<gun>.glb` and `arms_<gun>.glb`
for each gun of `Arsenal.hpp`, out of `swat.glb`, `rifle_west.glb`, `smg.glb`,
`shotgun.glb`, `sniper.glb`, `pistol.glb` and `smg_compact.glb`, with clips to
hold each with both hands, at the hip, aiming, sprinting or reloading, and to walk,
run or go crouched in eight ways. The sights,
`sight_<name>.glb`, are made there from nothing (CC0 too). Run it again after
changing where a gun or the hands are: `make_player.py --help`.

CC-BY 3.0: <https://creativecommons.org/licenses/by/3.0/>

## Changes

`assault_rifle.glb` got lighter colours: it was all black in the game. The four
characters and `fps_arms.glb` were converted, the other files are as downloaded:

- their skins, which shared one skeleton, were made one: the engine and raylib
  read only the first;
- their bones rest where they were bound (the T-pose), as the raylib renderer
  expects. The clips look the same: those that relied on the old rest got keys
  for it.

Give them a `components3d::Pose`: without one, raylib plays their clips itself
and gets their scale wrong.

## Animations

- Characters, all on one skeleton (`Head`, `Torso`, `Wrist.R`...). Each name
  comes after `CharacterArmature|`: `Death`, `Gun_Shoot`, `HitRecieve` (sic),
  `HitRecieve_2`, `Idle`, `Idle_Gun`, `Idle_Gun_Pointing`, `Idle_Gun_Shoot`,
  `Idle_Neutral`, `Idle_Sword`, `Interact`, `Kick_Left`, `Kick_Right`,
  `Punch_Left`, `Punch_Right`, `Roll`, `Run`, `Run_Back`, `Run_Left`,
  `Run_Right`, `Run_Shoot`, `Sword_Slash`, `Walk`, `Wave`. `player.glb` also has
  `Rifle`, `Rifle_Crouch`, `Rifle_Walk`, `Rifle_Run`, `Crouch`, `Crouch_Walk`.
- `fps_arms.glb`, the pistol in hand: `Armature|Grip`, `Armature|Idle`,
  `Armature|Reload`, `Armature|Shoot`.
