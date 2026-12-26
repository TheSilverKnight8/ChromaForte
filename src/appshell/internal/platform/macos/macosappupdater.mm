/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "macosappupdater.h"

#include <Cocoa/Cocoa.h>

#include "log.h"

using namespace mu::appshell;

// The parts of Sparkle that are used here. It is loaded while the app runs instead of linked:
// building then does not need it, and the app still opens if it cannot be loaded.
@protocol ChromaforteSparkleUpdater <NSObject>
- (BOOL)startUpdater:(NSError**)error;
- (void)checkForUpdatesInBackground;
@end

@protocol ChromaforteSparkleController <NSObject>
- (id)initWithStartingUpdater:(BOOL)startUpdater updaterDelegate:(id)updaterDelegate userDriverDelegate:(id)userDriverDelegate;
- (id<ChromaforteSparkleUpdater>)updater;
- (void)checkForUpdates:(id)sender;
@end

static NSString* sparklePath()
{
    return [[[NSBundle mainBundle] privateFrameworksPath] stringByAppendingPathComponent:@"Sparkle.framework"];
}

//! Null if Sparkle could not be started
static id<ChromaforteSparkleController> sparkleController()
{
    static id<ChromaforteSparkleController> controller = nil; // kept until the app quits
    static bool tried = false;
    if (tried) {
        return controller;
    }
    tried = true;

    NSError* error = nil;
    if (![[NSBundle bundleWithPath:sparklePath()] loadAndReturnError:&error]) {
        LOGE() << "Sparkle could not be loaded: " << (error ? [[error description] UTF8String] : "not found");
        return nil;
    }

    Class controllerClass = NSClassFromString(@"SPUStandardUpdaterController");
    if (!controllerClass) {
        LOGE() << "Sparkle has no SPUStandardUpdaterController";
        return nil;
    }

    id<ChromaforteSparkleController> newController
        = [(id<ChromaforteSparkleController>)[controllerClass alloc] initWithStartingUpdater:NO updaterDelegate:nil userDriverDelegate:nil];
    if (![[newController updater] startUpdater:&error]) {
        LOGE() << "Sparkle could not be started: " << (error ? [[error description] UTF8String] : "no reason given");
        return nil;
    }

    controller = newController;
    return controller;
}

bool MacOSAppUpdater::isAvailable() const
{
    return [[NSBundle mainBundle] objectForInfoDictionaryKey:@"SUFeedURL"] != nil
           && [[NSFileManager defaultManager] fileExistsAtPath:sparklePath()];
}

void MacOSAppUpdater::checkOnStartup()
{
    if (isAvailable()) {
        [[sparkleController() updater] checkForUpdatesInBackground];
    }
}

void MacOSAppUpdater::checkForUpdates()
{
    if (isAvailable()) {
        [sparkleController() checkForUpdates:nil];
    }
}
