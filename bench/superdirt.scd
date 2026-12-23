// Boots the audio server and SuperDirt, listening for Tidal on port 57120.
// Samples are read the first time they are played, so startup is quick.
// Set PRELOAD=1 to read them all at startup instead.
(
var stage = { |name| "STAGE % %".format(name, Main.elapsedTime.round(0.01)).postln };
stage.("classes compiled");
s.options.numBuffers = 1024 * 256;
s.options.memSize = 8192 * 32;
s.options.numWireBufs = 128;
s.options.maxNodes = 1024 * 32;
s.options.numOutputBusChannels = 2;
s.options.numInputBusChannels = 0;
s.waitForBoot {
	stage.("server booted");
	~dirt = SuperDirt(2, s);
	~dirt.doNotReadYet = "PRELOAD".getenv != "1";
	stage.("synths loaded");
	~dirt.loadSoundFiles;
	s.sync;
	stage.("samples loaded");
	~dirt.start(57120, 0 ! 12);
	stage.("ready");

	// Bench controls, sent by bench.py.
	OSCdef(\benchRecord, { |msg|
		s.recSampleFormat = "int16";
		s.record(msg[1].asString, numChannels: 2);
	}, '/bench/record');
	OSCdef(\benchStop, { s.stopRecording }, '/bench/stop');
	OSCdef(\benchCpu, {
		"BENCH_CPU avg % peak %".format(s.avgCPU.round(0.1), s.peakCPU.round(0.1)).postln;
	}, '/bench/cpu');

	File.use("/tmp/superdirt-ready", "w", { |f| f.write("ready") });
	"SUPERDIRT_READY".postln;
};
s.latency = 0.3;
)
