# kit.rb -- the build kit of this Fluxpinel.
#
# The kit is the set of files that a build of a native part needs: the
# compiler of spinel, its runtime, the source of Fluxpinel and the files
# that the build of Fluxpinel generates. The Makefile writes kit.conf, a
# line `name=value` for each one (the rule of kit.conf).

module Fluxpinel
  module Xpin
    class Kit
      NAMES = %w[stamp cc cflags libs off_flags native_flags spinel spin src tools kernel
                 overflow cpath library_path].freeze

      def self.read(path)
        unless File.file?(path)
          raise Failure, "the build kit of this Fluxpinel is not there (#{path})"
        end
        values = {}
        File.foreach(path) do |line|
          name, value = line.chomp.split("=", 2)
          values[name] = value if value
        end
        missing = NAMES - values.keys
        raise Failure, "#{path} has no #{missing.join(', ')}" unless missing.empty?
        new(values)
      end

      def initialize(values)
        @values = values
      end

      NAMES.each do |name|
        define_method(name) { @values[name] }
      end

      # the text of a file of flags, or "" for a name with no file
      def flags_of(path)
        path.empty? ? "" : File.read(path).strip
      end
    end
  end
end
