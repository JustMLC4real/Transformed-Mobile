package nl.sasrt.chip;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import nl.sasrt.settings.Renderer;

/**
 * The ways around faults of graphics drivers that can be taken, those that cost least first. Each renderer has its own
 * (host/justvk/ways.h, android/dxvk/vk_compat.h): what only the other one does needs no way around it.
 */
enum Way {
  /** Without the thread that gives the driver its commands (host/justvk/notes.h). */
  DRAWS_AT_ONCE(Of.JUSTVK, "SASRT_DRAWSATONCE=1", "fills", "lamps", "leaves", "packed", "shortlived", "uploads"),
  FORGETS_STATES(Of.BOTH, "SASRT_FORGETSTATES=1", "states"),
  STENCIL_MASK(Of.BOTH, "SASRT_STENCILMASK=1", "states"),
  STRIDE_AT_DRAW(Of.DXVK, "SASRT_STRIDEATDRAW=1", "models", "instances"),
  NEEDS_COLOUR(Of.BOTH, "SASRT_NEEDSCOLOUR=1", "depthalone"),
  ROUGH_DEPTH(Of.BOTH, "SASRT_ROUGHDEPTH=1", "depthlater"),
  VERTEX_WAIT(Of.BOTH, "SASRT_VERTEXWAIT=1", "depthlater", "leaves"),
  SAMPLER_SLOTS(Of.DXVK, "SASRT_SAMPLERSLOTS=1", "leaves", "packed", "uploads"),
  END_AT_HOLES(Of.BOTH, "SASRT_ENDATHOLES=1", "leaves", "leavesinstencil", "leavesinfront", "packed"),
  DEPTH_OF_HOLES(Of.BOTH, "SASRT_DEPTHOFHOLES=1", "leaves", "leavesinstencil", "leavesinfront"),
  NO_MARKS(Of.BOTH, "SASRT_NOMARKS=1", "lamps"),
  ONE_FORMAT(Of.DXVK, "SASRT_ONEFORMAT=1", ChipResult.SCREEN),
  NOT_DIRECT(Of.JUSTVK, "SASRT_DIRECT=0", ChipResult.SCREEN),
  OWN_WINDOW(Of.BOTH, "SASRT_OWNWINDOW=1", ChipResult.SCREEN),
  PLAIN(Of.DXVK, "SASRT_PLAIN=1", "fills"),
  /** Turnip without what it does wrong on small Adreno 6xx chips; the first word as android/native/player_driver.cpp has it. */
  PLAIN_TURNIP(Of.BOTH, "TU_DEBUG=noconform,sysmem,nobin,nolrz,noubwc", "states", "models", "depthlater", "leaves",
      "packed"),
  CAREFUL(Of.BOTH, "SASRT_CAREFUL=1"),
  /** The last resort: the other renderer altogether. */
  OTHER_RENDERER(Of.JUSTVK, Renderer.DXVK);

  private enum Of { BOTH, JUSTVK, DXVK }

  /** For the game. */
  final String option;
  private final Of renderer;
  /** The pictures that it is for. */
  private final List<String> pictures;

  Way(Of renderer, String option, String... pictures) {
    this.renderer = renderer;
    this.option = option;
    this.pictures = Arrays.asList(pictures);
  }

  /** Not for the drawing itself. */
  boolean isForScreen() {
    return pictures.contains(ChipResult.SCREEN);
  }

  /** Those that there are with this renderer and driver. */
  static List<Way> all(boolean isDxvk, boolean canBeDxvk, boolean canBeTurnip) {
    List<Way> all = new ArrayList<>();
    for (Way way : values()) {
      if (way.renderer != (isDxvk ? Of.JUSTVK : Of.DXVK) && (way != OTHER_RENDERER || canBeDxvk)
          && (way != PLAIN_TURNIP || canBeTurnip)) {
        all.add(way);
      }
    }
    return all;
  }

  /** Those for what went wrong, and unless there are to be no others, after them the rest. */
  static List<Way> inOrderFor(ChipResult result, List<Way> all, boolean noOthers) {
    List<Way> order = new ArrayList<>();
    for (boolean isMeant : noOthers ? new boolean[] {true} : new boolean[] {true, false}) {
      for (Way way : all) {
        if (way.pictures.stream().anyMatch(result::fails) == isMeant) {
          order.add(way);
        }
      }
    }
    return order;
  }
}
