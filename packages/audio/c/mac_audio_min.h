#ifndef BYM_MAC_AUDIO_MIN_H
#define BYM_MAC_AUDIO_MIN_H

#include <stdbool.h>
#include <stdint.h>

typedef unsigned char UInt8;
typedef unsigned int UInt32;
typedef uint64_t UInt64;
typedef int16_t SInt16;
typedef int32_t SInt32;
typedef int32_t OSStatus;
typedef double Float64;

typedef uint32_t AudioFormatID;
typedef uint32_t AudioFormatFlags;
typedef uint32_t AudioTimeStampFlags;
typedef uint32_t AudioObjectID;
typedef uint32_t AudioObjectPropertySelector;
typedef uint32_t AudioObjectPropertyScope;
typedef uint32_t AudioObjectPropertyElement;

typedef void *CFRunLoopRef;
typedef void *CFStringRef;

typedef struct BymAudioQueue *AudioQueueRef;
typedef struct BymAudioQueueBuffer *AudioQueueBufferRef;
typedef void (*AudioQueueOutputCallback)(void *user, AudioQueueRef queue, AudioQueueBufferRef buffer);

struct BymAudioQueueBuffer {
    const UInt32 mAudioDataBytesCapacity;
    void * const mAudioData;
    UInt32 mAudioDataByteSize;
    void *mUserData;
    const UInt32 mPacketDescriptionCapacity;
    void * const mPacketDescriptions;
    UInt32 mPacketDescriptionCount;
};

struct AudioStreamBasicDescription {
    Float64 mSampleRate;
    AudioFormatID mFormatID;
    AudioFormatFlags mFormatFlags;
    UInt32 mBytesPerPacket;
    UInt32 mFramesPerPacket;
    UInt32 mBytesPerFrame;
    UInt32 mChannelsPerFrame;
    UInt32 mBitsPerChannel;
    UInt32 mReserved;
};
typedef struct AudioStreamBasicDescription AudioStreamBasicDescription;

struct SMPTETime {
    SInt16 mSubframes;
    SInt16 mSubframeDivisor;
    UInt32 mCounter;
    UInt32 mType;
    UInt32 mFlags;
    SInt16 mHours;
    SInt16 mMinutes;
    SInt16 mSeconds;
    SInt16 mFrames;
};

struct AudioTimeStamp {
    Float64 mSampleTime;
    UInt64 mHostTime;
    Float64 mRateScalar;
    UInt64 mWordClockTime;
    struct SMPTETime mSMPTETime;
    AudioTimeStampFlags mFlags;
    UInt32 mReserved;
};
typedef struct AudioTimeStamp AudioTimeStamp;

struct AudioObjectPropertyAddress {
    AudioObjectPropertySelector mSelector;
    AudioObjectPropertyScope mScope;
    AudioObjectPropertyElement mElement;
};
typedef struct AudioObjectPropertyAddress AudioObjectPropertyAddress;

enum {
    noErr = 0,
    kAudioFormatLinearPCM = 0x6c70636d,
    kLinearPCMFormatFlagIsFloat = 1u << 0,
    kLinearPCMFormatFlagIsPacked = 1u << 3,
    kAudioTimeStampSampleTimeValid = 1u << 0,
    kAudioQueueProperty_IsRunning = 0x6171726e,
    kAudioObjectUnknown = 0,
    kAudioObjectSystemObject = 1,
    kAudioObjectPropertyScopeGlobal = 0x676c6f62,
    kAudioObjectPropertyScopeOutput = 0x6f757470,
    kAudioObjectPropertyElementMain = 0,
    kAudioHardwarePropertyDefaultOutputDevice = 0x644f7574,
    kAudioDevicePropertyLatency = 0x6c746e63,
    kAudioDevicePropertySafetyOffset = 0x73616674,
    kAudioDevicePropertyNominalSampleRate = 0x6e737274
};

OSStatus AudioQueueNewOutput(const struct AudioStreamBasicDescription *inFormat,
                             AudioQueueOutputCallback inCallbackProc, void *inUserData,
                             CFRunLoopRef inCallbackRunLoop, CFStringRef inCallbackRunLoopMode,
                             UInt32 inFlags, AudioQueueRef *outAQ);
OSStatus AudioQueueDispose(AudioQueueRef inAQ, bool inImmediate);
OSStatus AudioQueueAllocateBuffer(AudioQueueRef inAQ, UInt32 inBufferByteSize,
                                  AudioQueueBufferRef *outBuffer);
OSStatus AudioQueueEnqueueBuffer(AudioQueueRef inAQ, AudioQueueBufferRef inBuffer,
                                 UInt32 inNumPacketDescs, const void *inPacketDescs);
OSStatus AudioQueueStart(AudioQueueRef inAQ, const struct AudioTimeStamp *inStartTime);
OSStatus AudioQueueStop(AudioQueueRef inAQ, bool inImmediate);
OSStatus AudioQueuePause(AudioQueueRef inAQ);
OSStatus AudioQueueGetCurrentTime(AudioQueueRef inAQ, void *inTimeline,
                                  struct AudioTimeStamp *outTimeStamp, bool *outTimelineDiscontinuity);
OSStatus AudioQueueGetProperty(AudioQueueRef inAQ, UInt32 inID, void *outData, UInt32 *ioDataSize);
OSStatus AudioObjectGetPropertyData(AudioObjectID inObjectID, const struct AudioObjectPropertyAddress *inAddress,
                                    UInt32 inQualifierDataSize, const void *inQualifierData,
                                    UInt32 *ioDataSize, void *outData);

#endif
