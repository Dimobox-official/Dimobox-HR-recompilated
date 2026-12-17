// NumPad 1 on PC, TWIN on the VR wheel.
local id = ::dimoboxXR.addWeapon(1, 97, "TWIN", "Twin shot", {
    cap = 8, wait = 0.30, delay = 1.5, damage = 5.0,
    attack = function(ctx) {
        if (ctx.alt) {
            ctx.bullet(ctx.dir, 9.0);
        } else {
            local side = ctx.right * 0.025;
            ctx.bullet(ctx.dir - side);
            ctx.bullet(ctx.dir + side);
        }
        return true;
    }
});
if (!id) ::print("Twin shot registration failed\n");
