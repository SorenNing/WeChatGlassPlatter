#pragma once
#import <UIKit/UIKit.h>

// Objective-C surface of Sources/WGPGlass.swift. The vendor UIView is not linked.
@interface WGPGlass : NSObject
+ (UIBlurEffect *)materialForView:(UIView *)view;
+ (UIBlurEffect *)thinMaterialForView:(UIView *)view;
+ (UIBlurEffect *)ultraThinMaterialForView:(UIView *)view;
- (void)drawOn:(UIView *)host rect:(CGRect)rect radius:(CGFloat)radius;
- (void)drawOn:(UIView *)host rect:(CGRect)rect radius:(CGFloat)radius shadow:(BOOL)withShadow;
- (void)drawBubbleOn:(UIView *)host rect:(CGRect)rect radius:(CGFloat)radius shadow:(BOOL)withShadow;
- (void)detach;
@end

void WGPInstall(void);
