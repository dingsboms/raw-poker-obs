// win <pid>: lists that program's windows.
import Cocoa
let pid=Int32(CommandLine.arguments[1])!
 print("screen recording:",CGPreflightScreenCaptureAccess(),"accessibility:",AXIsProcessTrusted())
 for w in CGWindowListCopyWindowInfo([.optionAll],kCGNullWindowID) as! [[String:Any]] where w["kCGWindowOwnerPID"] as? Int32==pid {
  let b=w["kCGWindowBounds"] as! [String:Any]; print(w["kCGWindowNumber"]!,w["kCGWindowName"] ?? "-",b["Width"]!,b["Height"]!,w["kCGWindowIsOnscreen"] ?? 0)}
