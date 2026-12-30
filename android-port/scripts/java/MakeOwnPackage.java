package nl.sasrt.install;

import java.nio.file.Files;
import java.nio.file.Path;

/**
 * Makes the app with the icon of an iOS version, or of the PC version's program, on the computer, with the same code as on the device (OwnPackage).
 *
 * <p>usage: MakeOwnPackage (shared.apk) (icon) (out.apk) [unsigned]
 *
 * <p>Unsigned: to be signed. Else with the signature that the shared app has for it, as a device does. Prints the name
 * that the signature has in the shared app.
 */
final class MakeOwnPackage {
  public static void main(String[] arguments) throws Exception {
    byte[] shared = Files.readAllBytes(Path.of(arguments[0]));
    byte[] icon = Files.readAllBytes(Path.of(arguments[1]));
    if (ProgramIcon.isProgram(icon)) {
      icon = ProgramIcon.largest(icon);
    }
    boolean isUnsigned = arguments.length > 3;
    byte[] made = isUnsigned ? OwnPackage.make(shared, icon, new byte[0]) : OwnPackage.make(shared, icon);
    if (made == null) {
      throw new IllegalStateException("the shared app has no signature for this icon");
    }
    Files.write(Path.of(arguments[2]), made);
    System.out.println(OwnPackage.signatureFor(icon));
  }
}
