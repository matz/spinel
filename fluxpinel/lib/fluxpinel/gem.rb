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

  # The gems by name: those of the lock after bundler/setup, else those whose
  # lib directory is on $LOAD_PATH. The lock does not say which gems a group
  # has, so with a group left out it is the second. The Hash is brought up to
  # date when the lock or $LOAD_PATH has changed, and an entry that the program
  # wrote or deleted stays as it is.
  def self.loaded_specs
    @loaded_specs ||= {}
    lock = __fx_lock__
    lock = nil unless ENV["BUNDLE_WITHOUT"].to_s.empty? && ENV["BUNDLE_ONLY"].to_s.empty?
    return @loaded_specs if @__fx_listed && lock == @__fx_listed_lock && (lock || $LOAD_PATH == @__fx_listed_path)

    @__fx_listed_lock = lock
    @__fx_listed_path = $LOAD_PATH.dup
    @__fx_listed ||= {}
    found = __fx_loaded_gems(lock ? lock.split("\n") : $LOAD_PATH)
    @__fx_listed.delete_if do |name, spec|
      next false if found[name].equal?(spec)
      @loaded_specs.delete(name) if @loaded_specs[name].equal?(spec)
      true
    end
    found.each do |name, spec|
      next if @__fx_listed.key?(name) || @loaded_specs.key?(name)
      @__fx_listed[name] = @loaded_specs[name] = spec
    end
    @loaded_specs
  end

  # The path: and git: gems of the lock by lib directory, from bundler/setup:
  # the name and version of each gem that the directory has.
  def self.__fx_source_gems = @__fx_source_gems ||= {}

  # A gem for each directory that lies under a gem directory or is that of a
  # path: or git: gem, from the first directory of a name.
  def self.__fx_loaded_gems(dirs)
    roots = path
    found = {}
    dirs.each do |dir|
      next unless dir.is_a?(String) || dir.respond_to?(:to_path)
      dir = File.expand_path(dir)
      if (sources = __fx_source_gems[dir])
        sources.each { |name, version| found[name] ||= __fx_source_spec(dir, name, version) }
        next
      end
      root = roots.find { |r| dir.start_with?("#{File.expand_path(r)}/gems/") } or next
      full = dir.delete_prefix("#{File.expand_path(root)}/gems/").split("/").first
      spec = __fx_loaded_spec(File.expand_path(root), full)
      found[spec.name] ||= spec if spec
    end
    found
  end
  private_class_method :__fx_loaded_gems

  # The lock names the gem and its version; the gemspec is not read.
  def self.__fx_source_spec(dir, name, version)
    @__fx_specs ||= {}
    @__fx_specs[[dir, name]] ||= Specification.new(name, version).tap do |spec|
      spec.instance_variable_set(:@gem_dir, File.dirname(dir))
    end
  end
  private_class_method :__fx_source_spec

  # The specification of the gem in root/gems/full from the stub line of its
  # gemspec, or nil with no gemspec that can be read.
  def self.__fx_loaded_spec(root, full)
    @__fx_specs ||= {}
    key = "#{root}/#{full}"
    return @__fx_specs[key] if @__fx_specs.key?(key)
    file = ["", "default/"].map { |sub| "#{root}/specifications/#{sub}#{full}.gemspec" }.find { |f| File.file?(f) }
    stub = file && __fx_gem_stub(file)
    name, version, platform, paths = stub.to_s.split(" ", 4)
    return @__fx_specs[key] = nil unless version
    spec = Specification.new(name, version)
    spec.instance_variable_set(:@platform, Platform.new(platform))
    # (CRuby gives the real path of a gem directory that is a link)
    spec.instance_variable_set(:@gem_dir, File.directory?(key_dir = "#{root}/gems/#{full}") ? File.realpath(key_dir) : key_dir)
    spec.instance_variable_set(:@require_paths, paths.to_s.split("\0"))
    @__fx_specs[key] = spec
  rescue SystemCallError, ArgumentError
    @__fx_specs[key] = nil
  end
  private_class_method :__fx_loaded_spec

  class Specification
    # (the gemspec is not run, so what it says here is not read)
    def metadata = @metadata ||= {}

    attr_writer :platform

    def platform = @platform || "ruby"

    def full_name = platform.to_s == "ruby" ? "#{name}-#{version}" : "#{name}-#{version}-#{platform}"

    def full_require_paths = require_paths.map { |path| File.join(full_gem_path, path) }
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
