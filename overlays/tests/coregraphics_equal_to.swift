// CGPoint, CGSize and CGRect have equalTo(_:) on macOS too, next to ==
// https://developer.apple.com/documentation/corefoundation/cgrect/equalto(_:)
import CoreGraphics

let r = CGRect(x: 1, y: 2, width: 3, height: 4)
precondition(r.equalTo(r) && !r.equalTo(CGRect(x: 1, y: 2, width: 3, height: 5)))
precondition(CGPoint(x: 1, y: 2).equalTo(CGPoint(x: 1, y: 2)) && !CGPoint(x: 1, y: 2).equalTo(.zero))
precondition(CGSize(width: 1, height: 2).equalTo(CGSize(width: 1, height: 2)) && !CGSize(width: 1, height: 2).equalTo(.zero))
print("PASS: equalTo")
