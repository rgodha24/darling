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
#import <SpriteKit/SKTexture.h>
#import <AppKit/AppKit.h>

NS_ASSUME_NONNULL_BEGIN

@interface SKSpriteNode : SKNode {
    CGSize _size;
    CGPoint _anchorPoint;
    NSColor *_color;
    SKTexture *_texture;
}

- (instancetype)initWithTexture:(nullable SKTexture *)texture;
- (instancetype)initWithColor:(nullable NSColor *)color size:(CGSize)size NS_DESIGNATED_INITIALIZER;

@property (nonatomic) CGSize size;
@property (nonatomic) CGPoint anchorPoint;
@property (nonatomic, copy, nullable) NSColor *color;
@property (nonatomic, strong, nullable) SKTexture *texture;

@end

NS_ASSUME_NONNULL_END
