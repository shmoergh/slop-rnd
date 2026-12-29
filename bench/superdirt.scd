// Starts SuperDirt, listening for notes on port 57120. The audio server is a
// separate program that start-audio.sh starts at the same time, with the same
// options as below.
//
// Samples are read the first time they are played. At startup only their names
// and lengths are listed: first the ones used in the saved patterns, the rest
// once the sound is ready. Set PRELOAD=1 to read everything before that instead.
(
var preload = "PRELOAD".getenv == "1";
var folders = (SuperDirt.filenameSymbol.asString.dirname +/+ "../../Dirt-Samples/*").pathMatch
	.select { |path| path.endsWith("/") };
var session = "~/patterns/session.slop".standardizePath;
var words = if(File.exists(session)) { File.readAllString(session) } { "" }
	.collect { |c| if(c.isAlphaNum or: { c == $_ }) { c } { $  } }.split($ ).asSet;
var used = folders.select { |path| words.includes(path.basename) or: { path.basename == "arpy" } };
var here = thisProcess.nowExecutingPath.dirname;
var stage = { |name| "STAGE % %".format(name, Main.elapsedTime.round(0.01)).postln };
stage.("classes compiled");
s.options.numBuffers = 1024 * 256;
s.options.memSize = 8192 * 32;
s.options.numWireBufs = 128;
s.options.maxNodes = 1024 * 32;
s.options.numOutputBusChannels = 2;
s.options.numInputBusChannels = 0;
s.aliveThreadPeriod = 0.1;   // notice the server quickly
s.startAliveThread;
s.doWhenBooted {
	s.aliveThreadPeriod = 0.7;
	stage.("server booted");
	~dirt = SuperDirt(2, s);
	~dirt.doNotReadYet = preload.not;
	stage.("synths loaded");
	~dirt.loadSoundFiles(if(preload) { folders } { used });
	s.sync;
	stage.("samples loaded");
	~dirt.start(57120, 0 ! 12);
	(here +/+ "synths.scd").load;
	(here +/+ "dynamics.scd").load;
	(here +/+ "transport.scd").load;
	(here +/+ "meters.scd").load;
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

	// In small steps, so that patterns already playing stay in time.
	if(preload.not) {
		folders.reject { |path| used.includes(path) }.do { |path|
			~dirt.soundLibrary.loadSoundFileFolder(path, path.basename);
			0.002.wait;
		};
		stage.("all samples listed");
	};
};
s.latency = 0.3;
)
