package nl.sasrt.chip;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * The ways around faults of graphics drivers that can be taken (host/dxvk/vk_compat.h), those that cost least first.
 */
enum Way {
  FORGETS_STATES("SASRT_FORGETSTATES=1", "states"),
  STENCIL_MASK("SASRT_STENCILMASK=1", "states"),
  STRIDE_AT_DRAW("SASRT_STRIDEATDRAW=1", "models", "instances"),
  NEEDS_COLOUR("SASRT_NEEDSCOLOUR=1", "depthalone"),
  ROUGH_DEPTH("SASRT_ROUGHDEPTH=1", "depthlater"),
  VERTEX_WAIT("SASRT_VERTEXWAIT=1", "depthlater", "leaves"),
  SAMPLER_SLOTS("SASRT_SAMPLERSLOTS=1", "leaves", "packed", "uploads"),
  END_AT_HOLES("SASRT_ENDATHOLES=1", "leaves", "leavesinstencil", "leavesinfront", "packed"),
  DEPTH_OF_HOLES("SASRT_DEPTHOFHOLES=1", "leaves", "leavesinstencil", "leavesinfront"),
  NO_MARKS("SASRT_NOMARKS=1", "lamps"),
  ONE_FORMAT("SASRT_ONEFORMAT=1", ChipResult.SCREEN),
  OWN_WINDOW("SASRT_OWNWINDOW=1", ChipResult.SCREEN),
  PLAIN("SASRT_PLAIN=1", "fills"),
  CAREFUL("SASRT_CAREFUL=1");

  /** For the game. */
  final String option;
  /** The pictures that it is for. */
  private final List<String> pictures;

  Way(String option, String... pictures) {
    this.option = option;
    this.pictures = Arrays.asList(pictures);
  }

  /** Not for the drawing itself. */
  boolean isForScreen() {
    return pictures.contains(ChipResult.SCREEN);
  }

  /** Those for what went wrong, and unless there are to be no others, after them the rest. */
  static List<Way> inOrderFor(ChipResult result, boolean noOthers) {
    List<Way> order = new ArrayList<>();
    for (boolean isMeant : noOthers ? new boolean[] {true} : new boolean[] {true, false}) {
      for (Way way : values()) {
        if (way.pictures.stream().anyMatch(result::fails) == isMeant) {
          order.add(way);
        }
      }
    }
    return order;
  }
}
