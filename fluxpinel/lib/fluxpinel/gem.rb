# gem.rb -- Gem.path, Gem.find_files over $LOAD_PATH and the gems on the
# disk, and Gem::Deprecate, with which a gem marks a method as deprecated.
#
# The Gem of spinel is for a compiled program, which has no gems. This file
# runs after it (src/load.c). The gems are those of the gem directories
# that a require reads. The second line of an installed gemspec gives the
# name, the version, the platform and the require paths of its gem:
#   # stub: concurrent-ruby 1.3.5 ruby lib/concurrent-ruby

module Gem
  # The gem directories. GEM_PATH comes before GEM_HOME, as in RubyGems.
  def self.path
    dirs = __fx_gem_roots__.split(":")
    dirs.rotate! unless [ENV["GEM_HOME"], ENV["GEM_PATH"]].all? { |v| v.nil? || v.empty? }
    dirs.reject(&:empty?).uniq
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
    gems = path.flat_map do |root|
      Dir.glob("#{root}/specifications/{,default/}*.gemspec").filter_map do |spec|
        stub = File.foreach(spec).first(2).last.to_s.scrub[/\A# stub: (.*)/, 1]
        next unless stub
        name, version, _platform, paths = stub.split(" ", 4)
        base = "#{root}/gems/#{File.basename(spec, ".gemspec")}"
        [name, Version.new(version), paths.to_s.split("\0").map { |path| "#{base}/#{path}" }]
      end
    end
    gems.sort { |a, b| a[0] == b[0] ? b[1] <=> a[1] : a[0] <=> b[0] }.flat_map { |g| g[2] }
  end
  private_class_method :__fx_gem_lib_dirs

  def self.rubygems_version = @rubygems_version ||= Version.new(VERSION)

  # The file and the line depth frames out of the caller.
  def self.location_of_caller(depth = 1)
    at = caller_locations(depth + 1, 1)&.first
    at && [at.path, at.lineno]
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
