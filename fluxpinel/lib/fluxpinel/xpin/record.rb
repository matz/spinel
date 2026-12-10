# record.rb -- build/xpin/built: what the binary of a project came from.
#
# `xpin build` writes the file after the binary, a line `name=value` for
# each fact:
#
#   stamp      the stamp of the build kit
#   native_root, main
#              the settings
#   flags      the line of `spin flags`
#   started    the time when the build started (seconds of the epoch)
#   seconds    the time that the build took
#   source     a file that the binary came from, one line for each:
#              spin.toml and each file of the kernel
#
# `xpin run` reads it and tells whether the binary is up to date.

module Fluxpinel
  module Xpin
    class Record
      FILE = "build/xpin/built"
      BINARY = "build/xpin/fluxpinel"

      attr_reader :stamp, :native_root, :main, :flags, :started, :seconds, :sources

      # the record of the project, or nil for a project with no build
      def self.read(root)
        path = File.join(root, FILE)
        return nil unless File.file?(path) && File.file?(File.join(root, BINARY))
        new(File.readlines(path, chomp: true))
      end

      def self.text(stamp:, native_root:, main:, flags:, started:, seconds:, sources:)
        ["stamp=#{stamp}", "native_root=#{native_root}", "main=#{main}", "flags=#{flags}",
         "started=#{started}", "seconds=#{seconds}", *sources.map { |f| "source=#{f}" }].join("\n") + "\n"
      end

      def initialize(lines)
        @sources = []
        values = {}
        lines.each do |line|
          name, value = line.split("=", 2)
          next if value.nil?
          name == "source" ? @sources << value : values[name] = value
        end
        @stamp = values["stamp"].to_s
        @native_root = values["native_root"].to_s
        @main = values["main"].to_s
        @flags = values["flags"].to_s
        @started = values["started"].to_f
        @seconds = values["seconds"].to_f
      end

      # Why the binary is old, as a clause for a message, or nil for a
      # binary that is up to date. The check reads no file: it compares
      # the settings, and the time of each source file with the start of
      # the build.
      def stale(kit, settings, root)
        return "this Fluxpinel is not the one of the last build" if @stamp != kit.stamp
        if @native_root != settings.native_root.to_s || @main != settings.main.to_s
          return "the settings of [fluxpinel] are not those of the last build"
        end
        @sources.each do |file|
          name = file.delete_prefix(root + "/")
          return "#{name} is not there now" unless File.file?(file)
          return "#{name} is newer than the last build" if File.mtime(file).to_f > @started
        end
        # spin can write spin.lock in the build, so its time is compared
        # with the end of the build
        lock = File.join(root, "spin.lock")
        return "spin.lock is newer than the last build" if File.file?(lock) && File.mtime(lock).to_f > @started + @seconds
        nil
      end
    end
  end
end
