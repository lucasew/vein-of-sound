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
    return read_text([home stringByAppendingPathComponent:[@"../Resources/solver" stringByAppendingPathComponent:name]]);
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

int main(void) {
    @autoreleasepool {
        NSArray<NSString *> *args = NSProcessInfo.processInfo.arguments;
        if (args.count == 4 && [args[1] isEqualToString:@"prepare"]) return prepare(args[2], args[3]);
        if (args.count == 5 && [args[1] isEqualToString:@"unlock"]) return unlock(args[2], args[3], args[4]);
        fputs("usage: vein-unlock prepare PLAYER OUT | unlock SCRIPT SIGNATURE PACE\n", stderr);
        return 2;
    }
}
