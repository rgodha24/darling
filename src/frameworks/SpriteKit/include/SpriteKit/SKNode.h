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

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>

NS_ASSUME_NONNULL_BEGIN

@class SKScene;

@interface SKNode : NSObject {
    CGPoint _position;
    CGFloat _xScale;
    CGFloat _yScale;
    CGFloat _zRotation;
    NSMutableArray<SKNode *> *_children;
    SKNode *_parent;
    NSString *_name;
}

@property (nonatomic) CGPoint position;
@property (nonatomic) CGFloat xScale;
@property (nonatomic) CGFloat yScale;
@property (nonatomic) CGFloat zRotation;
@property (nonatomic, readonly) CGRect frame;
@property (nonatomic, readonly, copy) NSArray<SKNode *> *children;
@property (nonatomic, readonly, nullable) SKNode *parent;
@property (nonatomic, readonly, nullable) SKScene *scene;
@property (nonatomic, copy, nullable) NSString *name;

- (void)addChild:(SKNode *)node;
- (void)removeFromParent;
- (void)removeAllChildren;
- (CGRect)calculateAccumulatedFrame;
- (NSArray<SKNode *> *)objectForKeyedSubscript:(NSString *)key;

@end

NS_ASSUME_NONNULL_END
