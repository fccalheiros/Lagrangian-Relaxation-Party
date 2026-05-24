#include <iostream>
#include <algorithm>
#include "RGPVariable.h"

RGPVariable::RGPVariable(float coef, int name) :
    Variable(coef, name) {
}

RGPVariable::RGPVariable(float coef, int name, int x1, int y1, int x2, int y2) :
    Variable(coef, name) {
    setRectangle(x1, y1, x2, y2);
}

RGPVariable::RGPVariable(RGPVariable* v) :
    Variable(static_cast<Variable*>(v)) {
    _rectangle = v->_rectangle;

    _leftAlignedY = v->_leftAlignedY;
    _rightAlignedY = v->_rightAlignedY;
    _topAlignedX = v->_topAlignedX;
    _bottomAlignedX = v->_bottomAlignedX;
}

Variable* RGPVariable::CopyAndClean(Variable* v) {

    if (v == nullptr) {
        v = new RGPVariable(this);
    }
    else {

        RGPVariable* variable =  static_cast<RGPVariable*>(v);

        variable->_rectangle = _rectangle;

        variable->_leftAlignedY = _leftAlignedY;
        variable->_rightAlignedY = _rightAlignedY;
        variable->_topAlignedX = _topAlignedX;
        variable->_bottomAlignedX = _bottomAlignedX;
    }

    return Variable::CopyAndClean(v);
}

void RGPVariable::setRectangle(int x1, int y1, int x2, int y2) {
    _rectangle.topLeft.x = static_cast<short int>(x1);
    _rectangle.topLeft.y = static_cast<short int>(y1);
    _rectangle.bottomRight.x = static_cast<short int>(x2);
    _rectangle.bottomRight.y = static_cast<short int>(y2);
}

void RGPVariable::getRectangle(int& x1, int& y1, int& x2, int& y2) const {
    x1 = _rectangle.topLeft.x;
    y1 = _rectangle.topLeft.y;
    x2 = _rectangle.bottomRight.x;
    y2 = _rectangle.bottomRight.y;
}

void RGPVariable::printRectangle() const {
    std::cout
        << _rectangle.topLeft.x << " "
        << _rectangle.topLeft.y << " "
        << _rectangle.bottomRight.x << " "
        << _rectangle.bottomRight.y << '\n';
}

int RGPVariable::Perimeter() const {
    return 2 * ( (_rectangle.bottomRight.x - _rectangle.topLeft.x) +
                 (_rectangle.bottomRight.y - _rectangle.topLeft.y));
}

int RGPVariable::Area() const {
    return
        (_rectangle.bottomRight.x - _rectangle.topLeft.x) *
        (_rectangle.bottomRight.y - _rectangle.topLeft.y);
}

Segment RGPVariable::GetLeftVerticalSegment() const {

    Segment segment;

    segment.p1.x = _rectangle.topLeft.x;
    segment.p2.x = _rectangle.topLeft.x;
    segment.p1.y = std::min(_rectangle.topLeft.y, _leftAlignedY);
    segment.p2.y = std::max(_rectangle.bottomRight.y,_leftAlignedY);

    return segment;
}

Segment RGPVariable::GetRightVerticalSegment() const {

    Segment segment;

    segment.p1.x = _rectangle.bottomRight.x;
    segment.p2.x = _rectangle.bottomRight.x;
    segment.p1.y = std::min(_rectangle.topLeft.y,_rightAlignedY);
    segment.p2.y = std::max(_rectangle.bottomRight.y,_rightAlignedY);

    return segment;
}

Segment RGPVariable::GetTopHorizontalSegment() const {

    Segment segment;

    segment.p1.y = _rectangle.topLeft.y;
    segment.p2.y = _rectangle.topLeft.y;
    segment.p1.x = std::min(_rectangle.topLeft.x,_topAlignedX);
    segment.p2.x = std::max(_rectangle.bottomRight.x,_topAlignedX);

    return segment;
}

Segment RGPVariable::GetBottomHorizontalSegment() const {

    Segment segment;

    segment.p1.y = _rectangle.bottomRight.y;
    segment.p2.y = _rectangle.bottomRight.y;
    segment.p1.x = std::min(_rectangle.topLeft.x, _bottomAlignedX);
    segment.p2.x = std::max(_rectangle.bottomRight.x,_bottomAlignedX);

    return segment;
}

void RGPVariable::getLeftVerticalSegment(int& x, int& y1, int& y2) const {
    Segment segment = GetLeftVerticalSegment();
    x = segment.p1.x;
    y1 = segment.p1.y;
    y2 = segment.p2.y;
}

void RGPVariable::getRightVerticalSegment(int& x, int& y1, int& y2) const {
    Segment segment = GetRightVerticalSegment();
    x = segment.p1.x;
    y1 = segment.p1.y;
    y2 = segment.p2.y;
}

void RGPVariable::getTopHorizontalSegment(int& y, int& x1, int& x2) const {
    Segment segment = GetTopHorizontalSegment();
    y = segment.p1.y;
    x1 = segment.p1.x;
    x2 = segment.p2.x;
}

void RGPVariable::getBottomHorizontalSegment(int& y, int& x1, int& x2) const {
    Segment segment = GetBottomHorizontalSegment();
    y = segment.p1.y;
    x1 = segment.p1.x;
    x2 = segment.p2.x;
}

bool RGPVariable::IntersectSegments( const Segment& a, const Segment& b) {

    if (a.p1.x == a.p2.x) {

        if (b.p1.x >= a.p1.x) return false;
        if (b.p2.x <= a.p1.x) return false;
        if (a.p1.y >= b.p1.y) return false;
        if (a.p2.y <= b.p1.y) return false;

        return true;
    }

    if (a.p1.x >= b.p1.x) return false;
    if (a.p2.x <= b.p1.x) return false;
    if (b.p1.y >= a.p1.y) return false;
    if (b.p2.y <= a.p1.y) return false;

    return true;
}

bool RGPVariable::IntersectVerticalSegment(const Segment& vertical, const Segment& horizontal) {

    if (horizontal.p1.x >= vertical.p1.x) return false;
    if (horizontal.p2.x <= vertical.p1.x) return false;
    if (vertical.p1.y >= horizontal.p1.y) return false;
    if (vertical.p2.y <= horizontal.p1.y) return false;

    return true;
}

bool RGPVariable::IntersectHorizontalSegment(const Segment& horizontal, const Segment& vertical) {
    return IntersectVerticalSegment(vertical, horizontal);
}

bool RGPVariable::IntersectHorizontalWithVerticalPair(const Segment& horizontal, const Segment& left, const Segment& right) {

    // Assumes left and right are ordered by x coordinate.
    // Global rejection against both vertical segments.
    if (horizontal.p2.x <= left.p1.x) {
        return false;
    }
    if (horizontal.p1.x >= right.p1.x) {
        return false;
    }

    //Left vertical segment - Nested conditionals for better performance
    if (horizontal.p1.x < left.p1.x) {
        if (horizontal.p2.x > left.p1.x) {
            if (left.p1.y < horizontal.p1.y) {
                if (left.p2.y > horizontal.p1.y) {
                    return true;
                }
            }
        }
    }

    //Right vertical segment - Nested conditionals for better performance.
    if (horizontal.p2.x > right.p1.x) {
        if (horizontal.p1.x < right.p1.x) {
            if (right.p1.y < horizontal.p1.y) {
                if (right.p2.y > horizontal.p1.y) {
                    return true;
                }
            }
        }
    }

    return false;
}

bool RGPVariable::IntersectVerticalWithHorizontalPair(const Segment& vertical,const Segment& top,const Segment& bottom) {

    // Assumes top and bottom are ordered by y coordinate.
    // Global rejection against both horizontal segments.
    if (vertical.p2.y <= top.p1.y) {
        return false;
    }
    if (vertical.p1.y >= bottom.p1.y) {
        return false;
    }
 
     //Top horizontal segment - Nested conditionals for better performance.
    if (vertical.p1.y < top.p1.y) {
        if (vertical.p2.y > top.p1.y) {
            if (top.p1.x < vertical.p1.x) {
                if (top.p2.x > vertical.p1.x) {
                    return true;
                }
            }
        }
    }

     // Bottom horizontal segment - Nested conditionals for better performance.
    if (vertical.p2.y > bottom.p1.y) {
        if (vertical.p1.y < bottom.p1.y) {
            if (bottom.p1.x < vertical.p1.x) {
                if (bottom.p2.x > vertical.p1.x) {
                    return true;
                }
            }
        }
    }

    return false;
}

bool RGPVariable::Intersect(Variable* varBase) {
    // Segment retrieval is ordered to maximize early exits.

    RGPVariable* variable = static_cast<RGPVariable*>(varBase);

    Segment top = GetTopHorizontalSegment();
    Segment otherLeft = variable->GetLeftVerticalSegment();
    if (IntersectHorizontalSegment(top, otherLeft)) {
        return true;
    }

    Segment otherRight = variable->GetRightVerticalSegment();
    if (IntersectHorizontalSegment(top, otherRight)) {
        return true;
    }

    Segment bottom = GetBottomHorizontalSegment();
    if (IntersectHorizontalSegment(bottom, otherLeft)) {
        return true;
    }
    if (IntersectHorizontalSegment(bottom, otherRight)) {
        return true;
    }

    Segment left = GetLeftVerticalSegment();
    Segment otherTop = variable->GetTopHorizontalSegment();
    if (IntersectVerticalSegment(left, otherTop)) {
        return true;
    }

    Segment otherBottom = variable->GetBottomHorizontalSegment();
    if (IntersectVerticalSegment(left, otherBottom)) {
        return true;
    }

    Segment right = GetRightVerticalSegment();
    if (IntersectVerticalSegment(right, otherTop)) {
        return true;
    }
    if (IntersectVerticalSegment(right, otherBottom)) {
        return true;
    }

    return false;
}

void RGPVariable::getExtendedSegments(RectangleExtendedSegments& segments) const {
    segments.left = GetLeftVerticalSegment();
    segments.right = GetRightVerticalSegment();
    segments.top = GetTopHorizontalSegment();
    segments.bottom = GetBottomHorizontalSegment();
}

bool RGPVariable::Intersect(const RectangleExtendedSegments& segments) const {
    
     //Segment retrieval is ordered to maximize early exits.
    Segment top = GetTopHorizontalSegment();
    if (IntersectHorizontalSegment(top, segments.left)) {
        return true;
    }
    if (IntersectHorizontalSegment(top, segments.right)) {
        return true;
    }

    Segment bottom = GetBottomHorizontalSegment();
    if (IntersectHorizontalSegment(bottom, segments.left)) {
        return true;
    }
    if (IntersectHorizontalSegment(bottom, segments.right)) {
        return true;
    }

    Segment left = GetLeftVerticalSegment();
    if (IntersectVerticalSegment(left, segments.top)) {
        return true;
    }
    if (IntersectVerticalSegment(left, segments.bottom)) {
        return true;
    }

    Segment right = GetRightVerticalSegment();
    if (IntersectVerticalSegment(right, segments.top)) {
        return true;
    }
    if (IntersectVerticalSegment(right, segments.bottom)) {
        return true;
    }

    return false;
}

//bool RGPVariable::Intersect(const RectangleExtendedSegments& a, const RectangleExtendedSegments& b) {
//    if (IntersectHorizontalSegment(a.top, b.left)) {
//        return true;
//    }
//    if (IntersectHorizontalSegment(a.top, b.right)) {
//        return true;
//    }
//    if (IntersectHorizontalSegment(a.bottom, b.left)) {
//        return true;
//    }
//    if (IntersectHorizontalSegment(a.bottom, b.right)) {
//        return true;
//    }
//    if (IntersectVerticalSegment(a.left, b.top)) {
//        return true;
//    }
//    if (IntersectVerticalSegment(a.left, b.bottom)) {
//        return true;
//    }
//    if (IntersectVerticalSegment(a.right, b.top)) {
//        return true;
//    }
//    if (IntersectVerticalSegment(a.right, b.bottom)) {
//        return true;
//    }
//    return false;
//}

bool RGPVariable::Intersect(const RectangleExtendedSegments& a,const RectangleExtendedSegments& b) {

    if (IntersectHorizontalWithVerticalPair(a.top, b.left, b.right)) {
        return true;
    }

    if (IntersectHorizontalWithVerticalPair(a.bottom, b.left, b.right)) {
        return true;
    }

    if (IntersectVerticalWithHorizontalPair(a.left, b.top, b.bottom)) {
        return true;
    }

    if (IntersectVerticalWithHorizontalPair(a.right, b.top, b.bottom)) {
        return true;
    }

    return false;
}
