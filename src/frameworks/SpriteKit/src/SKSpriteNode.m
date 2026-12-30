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

#import <SpriteKit/SKSpriteNode.h>

@implementation SKSpriteNode

- (instancetype)init
{
    self = [super init];
    if (self) {
        _size = CGSizeZero;
        _anchorPoint = CGPointMake(0.5, 0.5);
    }
    return self;
}

- (instancetype)initWithTexture:(nullable SKTexture *)texture
{
    self = [self init];
    if (self) {
        _texture = [texture retain];
        if (texture != nil) {
            _size = [texture size];
        }
    }
    return self;
}

- (instancetype)initWithColor:(nullable NSColor *)color size:(CGSize)size
{
    self = [self init];
    if (self) {
        _color = [color copy];
        _size = size;
        _anchorPoint = CGPointMake(0.5, 0.5);
    }
    return self;
}

- (void)dealloc
{
    [_color release];
    [_texture release];
    [super dealloc];
}

- (CGSize)size { return _size; }
- (void)setSize:(CGSize)size { _size = size; }
- (CGPoint)anchorPoint { return _anchorPoint; }
- (void)setAnchorPoint:(CGPoint)anchorPoint { _anchorPoint = anchorPoint; }
- (nullable NSColor *)color { return _color; }
- (nullable SKTexture *)texture { return _texture; }
- (void)setTexture:(nullable SKTexture *)texture
{
    if (_texture != texture) {
        [_texture release];
        _texture = [texture retain];
    }
}

- (void)setColor:(nullable NSColor *)color
{
    if (_color != color) {
        [_color release];
        _color = [color copy];
    }
}

- (CGRect)contentFrame
{
    return CGRectMake(-_anchorPoint.x * _size.width, -_anchorPoint.y * _size.height,
        _size.width, _size.height);
}

@end
