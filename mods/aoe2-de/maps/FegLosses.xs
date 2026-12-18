// Every client writes the same totals. No unsynchronised player ID or game changes.
void main() {}

rule fegCounters
active
minInterval 1
{
    if (xsCreateFile(false)) {
        xsWriteInt(20480201);
        xsWriteInt(xsGetGameTime());
        for (p = 1; <= 8) {
            int losses = -1;
            if (p <= xsGetNumPlayers() && xsGetPlayerInGame(p)) {
                losses = 0;
                for (attacker = 0; <= 8) {
                    if (attacker != p) {
                        losses = losses + xsCeilToInt(xsPlayerAttribute(p, cAttributeKillsByGaia + attacker));
                    }
                }
            }
            xsWriteInt(losses);
        }
        xsWriteInt(20480201);
        xsCloseFile();
    }
}
