# gem.rb -- Gem.path, Gem.find_files over $LOAD_PATH and the gems on the
# disk, Gem::Platform, and Gem::Deprecate, with which a gem marks a method
# as deprecated.
#
# The Gem of spinel is for a compiled program, which has no gems. This file
# runs after it (src/load.c). The gems are those of the gem directories
# that a require reads. The second line of an installed gemspec gives the
# name, the version, the platform and the require paths of its gem:
#   # stub: concurrent-ruby 1.3.5 ruby lib/concurrent-ruby

module Gem
  # The gem directories. GEM_PATH comes before GEM_HOME, as in RubyGems.
  def self.path
    dirs = __fx_gem_roots__.split(File::PATH_SEPARATOR)
    dirs.rotate! unless [ENV["GEM_HOME"], ENV["GEM_PATH"]].all? { |v| v.nil? || v.empty? }
    dirs.reject(&:empty?).uniq
  end

  def self.dir
    home = ENV["GEM_HOME"]
    home.nil? || home.empty? ? default_dir : home
  end

  # Explicit gem paths and compiled programs skip the query to RubyGems.
  def self.default_dir
    dir = __fx_gem_roots__(true)
    return dir unless dir.empty?
    File.join(RbConfig::CONFIG["rubylibprefix"].to_s, "gems", RbConfig::CONFIG["ruby_version"].to_s)
  end

  def self.find_files(glob, check_load_path = true)
    dirs = check_load_path ? $LOAD_PATH.dup : []
    dirs.concat(__fx_gem_lib_dirs)
    files = dirs.flat_map do |dir|
      Dir.glob("#{glob}{,.rb,.so,.bundle}", base: dir).map { |f| File.expand_path(f, dir) }
    end
    files.select { |f| File.file?(f) }.uniq
  end

  # The lib directories of the gems by name, the newest version first.
  def self.__fx_gem_lib_dirs
    locked = __fx_lock__
    return locked.split("\n") if locked
    gems = path.flat_map do |root|
      Dir.glob("#{root}/specifications/{,default/}*.gemspec").filter_map do |spec|
        stub = __fx_gem_stub(spec)
        next unless stub
        name, version, _platform, paths = stub.split(" ", 4)
        base = "#{root}/gems/#{File.basename(spec, ".gemspec")}"
        [name, Version.new(version), paths.to_s.split("\0").map { |path| "#{base}/#{path}" }]
      end
    end
    gems.sort { |a, b| a[0] == b[0] ? b[1] <=> a[1] : a[0] <=> b[0] }.flat_map { |g| g[2] }
  end
  private_class_method :__fx_gem_lib_dirs

  # CRuby reads specifications/default only of its own gem directory, so a
  # gemspec there that cannot be read (a dangling link of a package manager)
  # is skipped. Another one raises, as in CRuby.
  def self.__fx_gem_stub(spec)
    File.foreach(spec).first(2).last.to_s.scrub[/\A# stub: (.*)/, 1]
  rescue SystemCallError
    raise unless File.basename(File.dirname(spec)) == "default"
  end
  private_class_method :__fx_gem_stub

  # The require paths of the gem of a gemspec, for bundler/setup.
  def self.__fx_require_paths(spec)
    stub = File.file?(spec) && __fx_gem_stub(spec)
    stub ? stub.split(" ", 4)[3].to_s.split("\0") : ["lib"]
  end

  def self.rubygems_version = @rubygems_version ||= Version.new(VERSION)

  # The file and the line depth frames out of the caller.
  def self.location_of_caller(depth = 1)
    at = caller_locations(depth + 1, 1)&.first
    at && [at.path, at.lineno]
  end

  # A platform string in its parts, as RubyGems reads it: the CPU, the OS
  # and the version of the OS (the libc, on Linux). "ruby" is no Platform.
  class Platform
    RUBY = "ruby"
    CURRENT = "current"

    attr_accessor :cpu, :os, :version

    def self.local(refresh: false)
      @local = nil if refresh
      @local ||= new(RUBY_PLATFORM)
    end

    def self.new(arch)
      case arch
      when CURRENT then local
      when RUBY, nil, "" then RUBY
      else super
      end
    end

    def initialize(arch)
      case arch
      when Array then @cpu, @os, @version = arch
      when String then __fx_parse(arch)
      when Platform then @cpu, @os, @version = arch.to_a
      else raise ArgumentError, "invalid argument #{arch.inspect}"
      end
    end

    def to_a = [@cpu, @os, @version]

    def to_s = to_a.compact.join(@cpu.nil? ? "" : "-")

    def ==(other) = self.class === other && to_a == other.to_a
    alias eql? ==

    def hash = to_a.hash

    # Does other, the platform that runs, take a gem of this one?
    def ===(other)
      return nil unless Platform === other
      # universal-mingw32 matches x64-mingw-ucrt
      return true if (@cpu == "universal" || other.cpu == "universal") &&
        @os.start_with?("mingw") && other.os.start_with?("mingw")

      ([nil, "universal"].include?(@cpu) || [nil, "universal"].include?(other.cpu) || @cpu == other.cpu ||
        (@cpu == "arm" && other.cpu.start_with?("armv"))) &&
        @os == other.os &&
        ((@os != "linux" && (@version.nil? || other.version.nil?)) ||
          (@os == "linux" && (normalized_linux_version == other.normalized_linux_version ||
            ["musl#{@version}", "musleabi#{@version}", "musleabihf#{@version}"].include?(other.version))) ||
          @version == other.version)
    end

    def normalized_linux_version
      libc = @version&.sub(/\Agnu/, "")&.sub(/eabi(hf)?\Z/, "")
      libc unless libc&.empty?
    end

    private def __fx_parse(arch)
      cpu, os = arch.sub(/-+$/, "").split("-", 2)
      @cpu = cpu&.match?(/i\d86/) ? "x86" : cpu
      if os.nil? # "java", with no CPU
        @cpu = nil
        os = cpu
      end

      @os, @version = case os
                      when /aix-?(\d+)?/ then ["aix", $1]
                      when /cygwin/ then ["cygwin", nil]
                      when /darwin-?(\d+)?/ then ["darwin", $1]
                      when "macruby" then ["macruby", nil]
                      when /^macruby-?(\d+(?:\.\d+)*)?/ then ["macruby", $1]
                      when /freebsd-?(\d+)?/ then ["freebsd", $1]
                      when "java", "jruby" then ["java", nil]
                      when /^java-?(\d+(?:\.\d+)*)?/ then ["java", $1]
                      when /^dalvik-?(\d+)?$/ then ["dalvik", $1]
                      when /^dotnet$/ then ["dotnet", nil]
                      when /^dotnet-?(\d+(?:\.\d+)*)?/ then ["dotnet", $1]
                      when /linux-?(\w+)?/ then ["linux", $1]
                      when /mingw32/ then ["mingw32", nil]
                      when /mingw-?(\w+)?/ then ["mingw", $1]
                      when /(mswin\d+)(?:[_-](\d+))?/
                        name, release = $1, $2
                        @cpu = "x86" if @cpu.nil? && name.end_with?("32")
                        [name, release]
                      when /netbsdelf/ then ["netbsdelf", nil]
                      when /openbsd-?(\d+\.\d+)?/ then ["openbsd", $1]
                      when /solaris-?(\d+\.\d+)?/ then ["solaris", $1]
                      when /wasi/ then ["wasi", nil]
                      when /^(\w+_platform)-?(\d+)?/ then [$1, $2]
                      else ["unknown", nil]
                      end
    end
  end

  module Deprecate
    class << self
      attr_writer :skip

      def skip = @skip ||= false

      def next_rubygems_major_version
        Version.new((Gem.rubygems_version.segments.first + 1).to_s)
      end
    end

    # Runs the block with no warning.
    def skip_during
      original = Deprecate.skip
      Deprecate.skip = true
      yield
    ensure
      Deprecate.skip = original
    end
    module_function :skip_during

    def deprecate(name, repl, year, month)
      __fx_deprecate(name, repl, format("on or after %4d-%02d.", year, month))
    end

    def rubygems_deprecate(name, replacement = :none, version = nil)
      __fx_deprecate(name, replacement, "in Rubygems #{version || Deprecate.next_rubygems_major_version}")
    end

    private def __fx_deprecate(name, repl, removal)
      old = "_deprecated_#{name}"
      class_eval do
        alias_method old, name
        define_method(name) do |*args, **opts, &block|
          unless Deprecate.skip
            target = is_a?(Module) ? "#{self}." : "#{self.class}#"
            use = repl == :none ? " with no replacement" : "; use #{repl} instead"
            warn "NOTE: #{target}#{name} is deprecated#{use}. It will be removed #{removal}\n" \
                 "#{target}#{name} called from #{Gem.location_of_caller.join(":")}."
          end
          send(old, *args, **opts, &block)
        end
      end
    end
  end
end
