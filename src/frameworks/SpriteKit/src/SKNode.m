/*
 This file is part of Darling.

 Copyright (C) 2019 Lubos Dolezel

 Darling is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 Darling is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/

#import <SpriteKit/SKNode.h>
#import <SpriteKit/SKScene.h>
#import <math.h>

static void collectDescendants(SKNode *node, NSMutableArray<SKNode *> *result)
{
    [result addObjectsFromArray:node.children];
    for (SKNode *child in node.children)
        collectDescendants(child, result);
}

@implementation SKNode

- (NSArray<SKNode *> *)objectForKeyedSubscript:(NSString *)key
{
    if (key == nil)
        return @[];
    if ([key isEqualToString:@".//*"] || [key isEqualToString:@"//*"]) {
        SKNode *start = self;
        if ([key isEqualToString:@"//*"]) {
            while (start->_parent != nil)
                start = start->_parent;
        }
        NSMutableArray<SKNode *> *result = [NSMutableArray array];
        collectDescendants(start, result);
        return result;
    }
    if ([key isEqualToString:@"*"])
        return [self children];
    NSMutableArray<SKNode *> *result = [NSMutableArray array];
    for (SKNode *child in [self children]) {
        if (child.name != nil && [child.name isEqualToString:key])
            [result addObject:child];
    }
    return result;
}

- (instancetype)init
{
    self = [super init];
    if (self) {
        _position = CGPointZero;
        _xScale = 1.0;
        _yScale = 1.0;
        _zRotation = 0.0;
        _children = [[NSMutableArray alloc] init];
    }
    return self;
}

- (void)dealloc
{
    for (SKNode *child in _children)
        child->_parent = nil;
    [_children release];
    [_name release];
    [super dealloc];
}

- (CGRect)contentFrame
{
    return CGRectNull;
}

- (CGPoint)position { return _position; }
- (void)setPosition:(CGPoint)position { _position = position; }
- (CGFloat)xScale { return _xScale; }
- (void)setXScale:(CGFloat)xScale { _xScale = xScale; }
- (CGFloat)yScale { return _yScale; }
- (void)setYScale:(CGFloat)yScale { _yScale = yScale; }
- (CGFloat)zRotation { return _zRotation; }
- (void)setZRotation:(CGFloat)zRotation { _zRotation = zRotation; }

- (NSArray<SKNode *> *)children
{
    return [[_children copy] autorelease];
}

- (nullable SKNode *)parent
{
    return _parent;
}

- (nullable NSString *)name { return _name; }
- (void)setName:(nullable NSString *)name
{
    if (_name != name) {
        [_name release];
        _name = [name copy];
    }
}

- (nullable SKScene *)scene
{
    if ([self isKindOfClass:[SKScene class]])
        return (SKScene *)self;
    return [_parent scene];
}

- (void)addChild:(SKNode *)node
{
    if (node == nil)
        return;
    if (node->_parent != nil)
        [node removeFromParent];
    [node retain];
    [_children addObject:node];
    node->_parent = self;
    [node release];
}

- (void)removeFromParent
{
    SKNode *parent = _parent;
    _parent = nil;
    [[parent->_children retain] autorelease];
    [parent->_children removeObjectIdenticalTo:self];
}

- (void)removeAllChildren
{
    for (SKNode *child in _children)
        child->_parent = nil;
    [_children removeAllObjects];
}

- (CGRect)_accumulatedLocalFrame
{
    CGRect local = [self contentFrame];
    BOOL hasLocal = !CGRectIsNull(local);
    for (SKNode *child in _children) {
        CGRect childFrame = [child calculateAccumulatedFrame];
        if (CGRectIsNull(childFrame))
            continue;
        if (!hasLocal) {
            local = childFrame;
            hasLocal = YES;
        } else {
            local = CGRectUnion(local, childFrame);
        }
    }
    if (!hasLocal)
        return CGRectZero;
    return local;
}

- (CGRect)calculateAccumulatedFrame
{
    CGRect local = [self _accumulatedLocalFrame];
    if (CGRectIsNull(local))
        return CGRectNull;
    CGFloat c = cos(_zRotation);
    CGFloat s = sin(_zRotation);
    CGFloat xs = local.origin.x * _xScale;
    CGFloat ys = local.origin.y * _yScale;
    CGFloat xe = (local.origin.x + local.size.width) * _xScale;
    CGFloat ye = (local.origin.y + local.size.height) * _yScale;
    CGFloat cornersX[4] = { xs, xe, xe, xs };
    CGFloat cornersY[4] = { ys, ys, ye, ye };
    CGFloat minX = INFINITY, minY = INFINITY, maxX = -INFINITY, maxY = -INFINITY;
    for (int i = 0; i < 4; i++) {
        CGFloat x = cornersX[i] * c - cornersY[i] * s + _position.x;
        CGFloat y = cornersX[i] * s + cornersY[i] * c + _position.y;
        if (x < minX) minX = x;
        if (x > maxX) maxX = x;
        if (y < minY) minY = y;
        if (y > maxY) maxY = y;
    }
    return CGRectMake(minX, minY, maxX - minX, maxY - minY);
}

- (CGRect)frame
{
    return [self calculateAccumulatedFrame];
}

@end
