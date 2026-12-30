// key <pid> <code>: sends one key press to that program only (36 is Return, 53 is Esc)
import Cocoa
let p=Int32(CommandLine.arguments[1])!,k=UInt16(CommandLine.arguments[2])!
for d in [true,false]{CGEvent(keyboardEventSource:nil,virtualKey:k,keyDown:d)!.postToPid(p);usleep(60000)}
