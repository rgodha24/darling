// NSApplicationDelegate.main(), which `@main` on the delegate class of an application calls, runs the application.
import AppKit

final class AppDelegate: NSObject, NSApplicationDelegate {}

_ = NotificationCenter.default.addObserver(forName: NSApplication.didFinishLaunchingNotification, object: nil, queue: nil) { _ in
	print("PASS: the application runs, \(type(of: NSApplication.shared))")
	exit(0)
}
AppDelegate.main()
print("FAIL: main() returned")
exit(1)
