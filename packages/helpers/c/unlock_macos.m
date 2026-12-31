#if __has_include(<Foundation/Foundation.h>)
#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>

static NSString *const kShim =
    @"function require(name) { return (lib.lib ?? lib)[name]; }"
     "if (typeof structuredClone !== 'function') { globalThis.structuredClone = x => JSON.parse(JSON.stringify(x)); }";

static NSString *read_text(NSString *path) {
    return [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:nil];
}

static NSString *solver_part(NSString *name) {
    NSString *home = NSProcessInfo.processInfo.arguments[0].stringByResolvingSymlinksInPath.stringByDeletingLastPathComponent;
    for (NSString *base in @[@"../Resources/solver", @"../assets/solver", @"../../assets/solver"]) {
        NSString *text = read_text([[home stringByAppendingPathComponent:base] stringByAppendingPathComponent:name]);
        if (text) return text;
    }
    NSString *cached = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Caches/vein-of-sound/assets/solver"];
    NSString *cached_text = read_text([cached stringByAppendingPathComponent:name]);
    if (cached_text) return cached_text;
    NSString *cwd = [NSFileManager.defaultManager.currentDirectoryPath stringByAppendingPathComponent:@"assets/solver"];
    return read_text([cwd stringByAppendingPathComponent:name]);
}

static NSDictionary *solve(NSDictionary *request) {
    JSContext *js = [JSContext new];
    NSString *lib = solver_part(@"lib.min.js");
    NSString *core = solver_part(@"core.min.js");
    if (!lib || !core) return nil;
    for (NSString *part in @[lib, kShim, core]) [js evaluateScript:part];
    JSValue *answer = [js[@"jsc"] invokeMethod:@"default" withArguments:@[request]];
    if (js.exception) return nil;
    return [answer isObject] ? answer.toDictionary : nil;
}

static int prepare(NSString *raw, NSString *out) {
    NSString *player = read_text(raw);
    if (!player) return 1;
    NSDictionary *answer = solve(@{@"type": @"player", @"player": player, @"requests": @[], @"output_preprocessed": @YES});
    NSString *ready = answer[@"preprocessed_player"];
    if (![ready isKindOfClass:NSString.class]) return 1;
    return [ready writeToFile:out atomically:YES encoding:NSUTF8StringEncoding error:nil] ? 0 : 1;
}

static NSString *invoke_direct(JSContext *js, JSValue *solver, NSString *method, NSString *arg) {
    js.exception = nil;
    JSValue *val = [solver invokeMethod:method withArguments:@[arg]];
    if (js.exception || !val.isString) return nil;
    NSString *out = val.toString;
    return out.length ? out : nil;
}

static JSValue *load_direct(JSContext *js, NSString *script) {
    NSString *player = read_text(script);
    if (!player.length) return nil;
    NSString *wrapped = [NSString stringWithFormat:@"(function(){var _result={};%@;return _result;})()", player];
    JSValue *solver = [js evaluateScript:wrapped];
    return js.exception || !solver.isObject ? nil : solver;
}

static int unlock(NSString *script, NSString *signature, NSString *pace) {
    JSContext *js = [JSContext new];
    JSValue *solver = load_direct(js, script);
    if (!solver) return 1;
    NSString *first = invoke_direct(js, solver, @"sig", signature);
    NSString *second = first ? invoke_direct(js, solver, @"n", pace) : nil;
    if (!first || !second) return 1;
    printf("%s\n%s\n", first.UTF8String, second.UTF8String);
    return fflush(stdout) == 0 ? 0 : 1;
}

int vein_unlock_prepare(const char *raw_c, const char *out_c) {
    @autoreleasepool {
        if (!raw_c || !out_c) return 1;
        return prepare([NSString stringWithUTF8String:raw_c], [NSString stringWithUTF8String:out_c]);
    }
}

int vein_unlock_solve(const char *script_c, const char *sig_c, const char *pace_c) {
    @autoreleasepool {
        if (!script_c || !sig_c || !pace_c) return 1;
        return unlock([NSString stringWithUTF8String:script_c], [NSString stringWithUTF8String:sig_c], [NSString stringWithUTF8String:pace_c]);
    }
}

#else
int vein_unlock_prepare(const char *raw, const char *out) {
    (void)raw;
    (void)out;
    return 1;
}

int vein_unlock_solve(const char *script, const char *sig, const char *pace) {
    (void)script;
    (void)sig;
    (void)pace;
    return 1;
}
#endif
