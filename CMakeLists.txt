# Ampersand Project
# Copyright (C) 2025, Bruce MacKinnon KC1FSZ
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# ( at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
#
cmake_minimum_required(VERSION 3.13)
project(ampersand C CXX ASM)

# A release build is given its version (the release workflow passes the tag)
if(AMP_RELEASE_VERSION)
  add_compile_definitions(AMP_RELEASE_VERSION="${AMP_RELEASE_VERSION}")
endif()
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 23)

# ----- Custom work needed to use  libpiper ----------------------------------

# A pre-build version of the libpiper run-time has been created to avoid the 
# complexity of building it on the fly.
# TODO: Figure out how to remove this.
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/libpiper/include
  COMMAND wget https://ampersand-asl.s3.us-west-1.amazonaws.com/releases/libpiper-${CMAKE_HOST_SYSTEM_PROCESSOR}.tar.gz -O ${CMAKE_CURRENT_BINARY_DIR}/libpiper-${CMAKE_HOST_SYSTEM_PROCESSOR}.tar.gz
  COMMAND ${CMAKE_COMMAND} -E tar xf ${CMAKE_CURRENT_BINARY_DIR}/libpiper-${CMAKE_HOST_SYSTEM_PROCESSOR}.tar.gz
  COMMENT "Unpacking libpiper"
  VERBATIM
)
add_custom_target(libpiper_untar DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/libpiper/include)

# This is the voice file we use (Amy, low quality)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/en_US-amy-low.onnx ${CMAKE_CURRENT_BINARY_DIR}/en_US-amy-low.onnx.json
  COMMAND wget https://ampersand-asl.s3.us-west-1.amazonaws.com/releases/libpiper-etc.tar.gz -O ${CMAKE_CURRENT_BINARY_DIR}/libpiper-etc.tar.gz
  COMMAND ${CMAKE_COMMAND} -E tar xf ${CMAKE_CURRENT_BINARY_DIR}/libpiper-etc.tar.gz
  COMMAND cp ${CMAKE_CURRENT_BINARY_DIR}/libpiper-etc/en_US-amy-low.onnx ${CMAKE_CURRENT_BINARY_DIR}/en_US-amy-low.onnx
  COMMAND cp ${CMAKE_CURRENT_BINARY_DIR}/libpiper-etc/en_US-amy-low.onnx.json ${CMAKE_CURRENT_BINARY_DIR}/en_US-amy-low.onnx.json
  COMMENT "Fetching voice"
  VERBATIM
)
add_custom_target(piper_voice DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/en_US-amy-low.onnx ${CMAKE_CURRENT_BINARY_DIR}/en_US-amy-low.onnx.json)

# ----- AMP Hub ---------------------------------------------------------------

add_executable(amp-hub
  src/main.cpp
  src/service-thread.cpp
  src/NumberAuthorizerStd.cpp
  amp-core/src/EventLoop.cpp
  amp-core/src/Message.cpp
  amp-core/src/Line.cpp
  amp-core/src/LineIAX2.cpp
  amp-core/src/PrivateNodes.cpp
  amp-core/src/LocalUsersFile.cpp
  amp-core/src/LineIAX2_base.cpp
  amp-core/src/IAX2FrameFull.cpp
  amp-core/src/IAX2Util.cpp
  amp-core/src/RegisterTask.cpp
  amp-core/src/NodeCheck.cpp
  src/node-check.cpp
  amp-core/src/StatsTask.cpp
  amp-core/src/Transcoder_G711_ULAW.cpp
  amp-core/src/Transcoder_SLIN_48K.cpp
  amp-core/src/Transcoder_SLIN_16K.cpp
  amp-core/src/Transcoder_SLIN_8K.cpp
  amp-core/src/Transcoder_G726.cpp
  amp-core/src/Transcoder_GSM.cpp
  amp-core/src/RtcpPackets.cpp
  amp-core/src/EchoLinkDirectory.cpp
  amp-core/src/LineEchoLink.cpp
  amp-core/src/LineUsrp.cpp
  amp-core/src/Transcoder_G722.cpp
  amp-core/src/Transcoder_Opus.cpp
  amp-core/src/AppAuthValidatorCurl.cpp
  amp-core/src/AudioFile.cpp
  amp-core/src/Bridge.cpp
  amp-core/src/NodeLists.cpp
  amp-core/src/BridgeLinks.cpp
  amp-core/src/BridgeTrunks.cpp
  amp-core/src/BridgeRxTimeout.cpp
  amp-core/src/BridgeBridging.cpp
  amp-core/src/NodeDatabase.cpp
  amp-core/src/FileRefresher.cpp
  amp-core/src/CallCountries.cpp
  amp-core/src/CallerLanguages.cpp
  amp-core/src/LinksFile.cpp
  amp-core/src/HubActions.cpp
  amp-core/src/AmiServer.cpp
  amp-core/src/NodeDirectory.cpp
  amp-core/src/CentralLink.cpp
  amp-core/src/NodeArchive.cpp
  amp-core/src/LogFile.cpp
  amp-core/src/ConnectLog.cpp
  amp-core/src/AprsDecoder.cpp
  amp-core/src/StreamMixer.cpp
  amp-core/src/BridgeCall.cpp
  amp-core/src/BridgeIn.cpp
  amp-core/src/BridgeOut.cpp
  amp-core/src/Resampler.cpp
  amp-core/src/ThreadUtil.cpp
  amp-core/src/MultiRouter.cpp
  amp-core/src/KerchunkFilter.cpp
  amp-core/src/TTSService.cpp
  amp-core/src/Loudness.cpp
  amp-core/src/ElevenLabsTTS.cpp
  amp-core/src/SpeechCache.cpp
  amp-core/src/SpeechPieces.cpp
  amp-core/src/ProgramUtils.cpp
  amp-core/src/LineParrot.cpp
  amp-core/src/SubAudibleDetector.cpp
  amp-core/src/ParrotSummary.cpp
  amp-core/src/WavArchive.cpp
  amp-core/src/SquelchTrim.cpp
  amp-core/src/NoiseReducer.cpp
  amp-core/src/rnnoise/rnnoise-all.c
  amp-core/src/PlaybackQueue.cpp
  amp-core/src/voter/VoterUtil.cpp
  amp-core/src/voter/VoterPeer.cpp
  amp-core/src/voter/LineVoter.cpp
  kc1fsz-tools-cpp/src/Common.cpp
  kc1fsz-tools-cpp/src/TaggedBuffer.cpp
  kc1fsz-tools-cpp/src/NetUtils.cpp
  kc1fsz-tools-cpp/src/MicroDNS.cpp
  kc1fsz-tools-cpp/src/StdPollTimer.cpp
  kc1fsz-tools-cpp/src/DTMFDetector2.cpp
  kc1fsz-tools-cpp/src/fixed_math.cpp
  kc1fsz-tools-cpp/src/linux/StdClock.cpp
  kc1fsz-tools-cpp/src/linux/MTLog.cpp
  kc1fsz-tools-cpp/src/md5/md5c.c
  itu-g711-codec/src/codec.cpp
  itu-g711-codec/src/Plc.cpp
  cmsis-dsp-mock/src/main.cpp
  cmsis-dsp-mock/src/main-float.cpp
  ed25519/src/add_scalar.c
  ed25519/src/ge.c
  ed25519/src/keypair.c
  ed25519/src/seed.c
  ed25519/src/sign.c
  ed25519/src/fe.c
  ed25519/src/key_exchange.c
  ed25519/src/sc.c
  ed25519/src/sha512.c
  ed25519/src/verify.c
  g726-codec/src/g711.c
  g726-codec/src/g72x.c
  g726-codec/src/g726_32.c
  libg722/g722_encode.c
  libg722/g722_decode.c
)
# (RNNoise must not be built with -ffast-math)
set_source_files_properties(amp-core/src/rnnoise/rnnoise-all.c PROPERTIES COMPILE_OPTIONS "-fno-fast-math;-w")
target_compile_options(amp-hub PRIVATE -Wall -Wpedantic -g -O3 -mtune=native -ffast-math)

add_dependencies(amp-hub libpiper_untar)
add_dependencies(amp-hub piper_voice)

target_include_directories(amp-hub PRIVATE src)
target_include_directories(amp-hub PRIVATE include)
target_include_directories(amp-hub PRIVATE kc1fsz-tools-cpp/include)
target_include_directories(amp-hub PRIVATE itu-g711-codec/src)
target_include_directories(amp-hub PRIVATE cmsis-dsp-mock/include)
target_include_directories(amp-hub PRIVATE ed25519/src)
target_include_directories(amp-hub PRIVATE amp-core/include)
target_include_directories(amp-hub PRIVATE cpp-httplib)
target_include_directories(amp-hub PRIVATE json/include)
target_include_directories(amp-hub PRIVATE g726-codec/src)
target_include_directories(amp-hub PRIVATE libg722)

# The untared libpiper
target_include_directories(amp-hub PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/libpiper/include)
# TODO: REMOVE
target_include_directories(amp-hub PRIVATE amp-core/src)
target_link_libraries(amp-hub -lcurl)
target_link_libraries(amp-hub -lopus -lgsm)

# Local control socket and the amp-rx command (the equivalent of 
# "asterisk -rx" for scripts)
target_sources(amp-hub PRIVATE
  amp-core/src/ControlServer.cpp
  amp-core/src/NodeCommands.cpp
  amp-core/src/NodeControl.cpp
)
add_executable(amp-hub-rx amp-core/src/tools/amp-rx.cpp)
target_compile_definitions(amp-hub-rx PRIVATE AMP_RX_NAME="amp-hub-rx" AMP_RX_SOCKET="/run/amp-hub/control.sock")

# Icecast streaming: MP3 (LAME) to an Icecast server (libshout). It's optional,
# without these libraries the program builds but can't stream. On Debian: 
# apt install libmp3lame-dev libshout3-dev
find_library(AMP_LAME_LIB mp3lame HINTS /opt/homebrew/lib /usr/local/lib)
find_library(AMP_SHOUT_LIB shout HINTS /opt/homebrew/lib /usr/local/lib)
find_path(AMP_LAME_INCLUDE lame/lame.h HINTS /opt/homebrew/include /usr/local/include)
find_path(AMP_SHOUT_INCLUDE shout/shout.h HINTS /opt/homebrew/include /usr/local/include)
if (AMP_LAME_LIB AND AMP_SHOUT_LIB AND AMP_LAME_INCLUDE AND AMP_SHOUT_INCLUDE)
  message(STATUS "Icecast streaming enabled")
  target_sources(amp-hub PRIVATE
    amp-core/src/StreamConfig.cpp
    amp-core/src/StreamService.cpp
    amp-core/src/Mp3Encoder.cpp
    amp-core/src/Mp3Stream.cpp
  )
  target_compile_definitions(amp-hub PRIVATE AMP_ICECAST)
  target_include_directories(amp-hub PRIVATE ${AMP_LAME_INCLUDE} ${AMP_SHOUT_INCLUDE})
  target_link_libraries(amp-hub ${AMP_LAME_LIB} ${AMP_SHOUT_LIB})
else()
  message(STATUS "Icecast streaming disabled (libmp3lame and libshout not found)")
endif()
target_link_directories(amp-hub PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/libpiper)
target_link_directories(amp-hub PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/libpiper/lib)
target_link_libraries(amp-hub -lpiper -lonnxruntime)

# Installation 
install(TARGETS amp-hub amp-hub-rx RUNTIME DESTINATION ${CMAKE_INSTALL_PREFIX}/bin COMPONENT amp-hub)
install(FILES scripts/install.sh DESTINATION ${CMAKE_INSTALL_PREFIX} COMPONENT amp-hub)
install(FILES scripts/upgrade.sh DESTINATION ${CMAKE_INSTALL_PREFIX} COMPONENT amp-hub)
install(FILES etc/amp-hub.env DESTINATION ${CMAKE_INSTALL_PREFIX}/etc COMPONENT amp-hub)
install(FILES etc/amp-hub.service DESTINATION ${CMAKE_INSTALL_PREFIX}/etc COMPONENT amp-hub)
# Files needed for Piper TTS
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/libpiper-${CMAKE_HOST_SYSTEM_PROCESSOR}/libpiper.so DESTINATION ${CMAKE_INSTALL_PREFIX}/lib COMPONENT amp-hub)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/libpiper-${CMAKE_HOST_SYSTEM_PROCESSOR}/lib/libonnxruntime.so.1 DESTINATION ${CMAKE_INSTALL_PREFIX}/lib COMPONENT amp-hub)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/libpiper-${CMAKE_HOST_SYSTEM_PROCESSOR}/lib/libonnxruntime.so.1.22.0 DESTINATION ${CMAKE_INSTALL_PREFIX}/lib COMPONENT amp-hub)

