#pragma once

class mgCTexture;
enum class MgTextureColorMode {
    IconHighlight,
    Grey,
    Sepia,
    PartyLocked,
    CyanExit
};
mgCTexture *MgTextureCreateColorVariant(const mgCTexture *source, char *name, MgTextureColorMode mode);
void        MgTextureSetDrawVariant(const mgCTexture *source, mgCTexture *variant);
mgCTexture *MgTextureDrawVariant(mgCTexture *source);
