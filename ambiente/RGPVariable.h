#ifndef RGPVARIABLE_H
#define RGPVARIABLE_H

#include "Variable.h"

struct Point {
    short int x = 0;
    short int y = 0;
};

struct Segment {
    Point p1;
    Point p2;
};

struct Rect {
    Point topLeft;
    Point bottomRight;
};

struct RectangleExtendedSegments {
    Segment left;
    Segment right;
    Segment top;
    Segment bottom;
};

class RGPVariable : public Variable {

protected:
    
     // Rectangle geometry stored using short int
     // coordinates to reduce memory usage. All RGP grid coordinates
     // are expected to fit in short int before being stored here.
    Rect _rectangle;

    
    //Coordinates of the original RGP point aligned
    // with each rectangle side.
    short int _leftAlignedY = 0;
    short int _rightAlignedY = 0;

    short int _topAlignedX = 0;
    short int _bottomAlignedX = 0;

public:

    // Constructors and copy operations.
    RGPVariable() = default;

    RGPVariable(float coef, int name = 0);

    RGPVariable(float coef, int name,
        int x1, int y1,
        int x2, int y2);

    RGPVariable(RGPVariable* v);

    Variable* CopyAndClean(Variable* v) override;

    // Rect geometry.
    void setRectangle(int x1, int y1, int x2, int y2);

    void getRectangle(int& x1, int& y1,
        int& x2, int& y2) const;

    void printRectangle() const;

    int Perimeter() const;

    int Area() const;

    // Extended segment configuration.
    void setLeftVerticalAlignment(int alignedY) {
        _leftAlignedY = static_cast<short int>(alignedY);
    }

    void setRightVerticalAlignment(int alignedY) {
        _rightAlignedY = static_cast<short int>(alignedY);
    }

    void setTopHorizontalAlignment(int alignedX) {
        _topAlignedX = static_cast<short int>(alignedX);
    }

    void setBottomHorizontalAlignment(int alignedX) {
        _bottomAlignedX = static_cast<short int>(alignedX);
    }

    // Segment retrieval.
    void getLeftVerticalSegment(int& x, int& y1, int& y2) const;

    void getRightVerticalSegment(int& x, int& y1, int& y2) const;

    void getTopHorizontalSegment(int& y, int& x1, int& x2) const;

    void getBottomHorizontalSegment(int& y, int& x1, int& x2) const;

    void getExtendedSegments(RectangleExtendedSegments& segments) const;

    // Intersection tests.
    bool Intersect(Variable* varBase) override;

    bool Intersect(const RectangleExtendedSegments& segments) const;

    static bool Intersect(const RectangleExtendedSegments& a, const RectangleExtendedSegments& b);

protected:

    // Generic segment intersection test.
    bool IntersectSegments(const Segment& a, const Segment& b);

    // Optimized case for vertical segments.
    static bool IntersectVerticalSegment(const Segment& vertical, const Segment& horizontal);

    // Optimized case for horizontal segments.
    static bool IntersectHorizontalSegment(const Segment& horizontal, const Segment& vertical);

    // Optimized case for Horizontal against two Vertical.
    static bool IntersectHorizontalWithVerticalPair(const Segment& horizontal, const Segment& left, const Segment& right);

    // Optimized case for Vertical against two horizontal.
    static bool IntersectVerticalWithHorizontalPair(const Segment& vertical, const Segment& top, const Segment& bottom);


    Segment GetLeftVerticalSegment() const;

    Segment GetRightVerticalSegment() const;

    Segment GetTopHorizontalSegment() const;

    Segment GetBottomHorizontalSegment() const;
};

#endif
