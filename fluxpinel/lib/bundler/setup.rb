# bundler/setup -- the versions of the gems that Gemfile.lock names.
#
# The lock is that of the Gemfile of BUNDLE_GEMFILE, or of the first one
# from the current directory upward. After this file a require takes a gem
# of the lock and no other (fx_gem_lib_find of src/load.c). CRuby's Bundler
# writes the lock and installs the gems, and nothing here reads the Gemfile.
# Bundler.require loads the gems of the groups that .bundle/spinel.require
# has, as CRuby's Bundler loads those of the Gemfile.
#
# The lock does not tell which of its gems this machine needs: a gem of a
# group that was left out, or of another platform, is in it too. A gem that
# is not installed is thus no error here. The LoadError of a later require
# names it.
require "rubygems"
require_relative "require_file"

module Bundler
  class GemfileNotFound < BundlerError; end
  class LockfileError < BundlerError; end
  class GemNotFound < BundlerError; end

  class GemRequireError < BundlerError
    attr_reader :orig_exception

    def initialize(orig_exception, message)
      super("#{message}\nGem Load Error is: #{orig_exception.message} (#{orig_exception.class})")
      @orig_exception = orig_exception
    end
  end

  class << self
    # A binary of `xpin compile` has no Bundler.require.
    unless Gem.__fx_compiled?
      def require(*groups)
        groups.map!(&:to_sym)
        groups = [:default] if groups.empty?
        raise GemfileNotFound, "Could not locate Gemfile" unless @__fx_found
        wanted = RequireFile.read(@__fx_found).reject do |_, in_groups, _|
          !in_groups.any? { |group| groups.include?(group.to_sym) }
        end
        __fx_check_locked(wanted.map(&:first))
        wanted.map do |name, _, files|
          __fx_require_gem(name, files)
          name
        end
      end
    end

    private

    # CRuby's Bundler raises for a gem that the lock does not have or that is
    # not installed, and so does Bundler.require, before it loads one. A
    # library of Fluxpinel and Bundler itself need no line of the lock.
    def __fx_check_locked(names)
      raise LockfileError, "#{@__fx_lockfile} not found: run `bundle install`" unless @__fx_names
      names.each do |name|
        next if name == "bundler" || Gem.__fx_library?(name) || Gem.__fx_library?(name.tr("-", "/"))
        if (dir = @__fx_unlisted[name])
          raise GemNotFound, "Could not load gem '#{name}': a folder with a line break in its name cannot be searched: #{dir.inspect}"
        end
        raise GemNotFound, "Could not find gem '#{name}' of the lockfile in the installed gems" if @__fx_missing.include?(name)
        next if @__fx_names.key?(name)
        raise GemNotFound, "Could not find gem '#{name}' for this platform in #{@__fx_lockfile}: run `bundle install`"
      end
    end

    # A method of Bundler that is not here: the error names it. respond_to?
    # stays false.
    def method_missing(name, *args)
      raise NoMethodError.new("undefined method '#{name}' for module Bundler: Fluxpinel does not have Bundler.#{name}",
                              name, args, receiver: self)
    end

    # A gem with no require: loads by its name, "a-b" also as "a/b", and a
    # gem that has no file of that name loads nothing.
    def __fx_require_gem(name, files)
      (files || [name]).each do |file|
        path = file
        first = nil
        begin
          Kernel.require path
        rescue LoadError => e
          own = e.path == path
          if own && !files && path.include?("-")
            first = e
            path = path.tr("-", "/")
            retry
          end
          # (the error of the name with the hyphen, where the gem has a file of that name)
          e = first if first && __fx_has_file?(name, file)
          next if own && !files && !__fx_outside_lib?(name) && !__fx_has_file?(name, file) && !__fx_has_file?(name, path)
          raise GemRequireError.new(e, "There was an error while trying to load the gem '#{file}'.")
        rescue StandardError => e
          raise GemRequireError.new(e, "There was an error while trying to load the gem '#{file}'.")
        end
      end
    end

    # A file that the gem has for the name, as a compiled extension, is not
    # passed over: CRuby loads it, from lib/, from another require path of a
    # path or git gem, or from the extensions folder of an installed one.
    def __fx_has_file?(name, path)
      file = "#{path}.{rb,so,bundle}"
      (@__fx_dirs[name] || []).any? { |dir| !Dir.glob(file, base: dir).empty? } ||
        ((root = @__fx_roots[name]) && __fx_more_paths?(root, name) && !Dir.glob("{*,*/*}/#{file}", base: root).empty?) ||
        Gem.path.any? { |home| !Dir.glob("extensions/*/*/#{@__fx_full[name]}/#{file}", base: home).empty? }
    end

    # Whether the gemspec of a gem with no lib/ names require paths other
    # than lib: CRuby loads from them.
    def __fx_outside_lib?(name)
      dir = @__fx_nolib[name] and __fx_more_paths?(dir, name)
    end

    # Whether the gemspec in dir names require paths other than lib.
    def __fx_more_paths?(dir, name)
      # (Bundler writes the gemspec of a git gem again, with "lib".freeze)
      lib = /["']lib["'](?:\.freeze)?/
      words = /%[wW](?:\[\s*lib\s*\]|\(\s*lib\s*\)|\{\s*lib\s*\}|<\s*lib\s*>|(?<mark>[^\sA-Za-z0-9\[({<])\s*lib\s*\k<mark>)/
      plain = /\brequire_paths?\s*=\s*(?:\[\s*#{lib}\s*,?\s*\]|#{lib}|#{words})(?:\.freeze)?[ \t\r]*(?=[;#}\n]|\z)/
      # (a line that is all comment names nothing)
      File.binread("#{dir}/#{name}.gemspec").gsub(/^[ \t]*#.*$/, "").gsub(plain, "").match?(/require_path/)
    end

    def __fx_gemfile
      given = ENV["BUNDLE_GEMFILE"].to_s
      unless given.empty?
        given = File.expand_path(given)
        raise GemfileNotFound, "#{given} not found" unless File.file?(given)
        return given
      end
      dir = Dir.pwd
      loop do
        found = ["gems.rb", "Gemfile"].map { |name| File.join(dir, name) }.find { |file| File.file?(file) }
        return found if found || dir == File.dirname(dir)
        dir = File.dirname(dir)
      end
    end

    # The variants of each gem of the lock by its name, each as
    # [name, version, platform, source].
    def __fx_locked(lock)
      text = File.read(lock)
      raise LockfileError, "#{lock} is not a lockfile of Bundler" if !text.valid_encoding? || text.match?(/\A\s*^    \S|^(?:<{7}|={7}|>{7}|\|{7})/)
      source = nil
      gems = {}
      text.each_line(chomp: true) do |line|
        case line
        when /\A\S/ then source = { type: line }
        when /\A  (remote|revision|glob): (.*)/ then source[$1.to_sym] = $2
        when /\A    (\S+) \(([^-)]+)(?:-(.+))?\)\z/ then (gems[$1] ||= []) << [$1, $2, $3, source]
        end
      end
      gems
    end

    # The lib directories of an installed gem of the lock, or nil.
    def __fx_lib_dirs(root, name, version, platform, source)
      case source[:type]
      when "PATH"
        dir = File.expand_path(source[:remote], root)
        cached = "#{root}/vendor/cache/#{File.basename(dir)}"
        __fx_source_dirs([File.exist?(cached) ? cached : dir], source[:glob], name)
      when "GIT"
        # (Source::Git#base_name of Bundler)
        repo = File.basename(source[:remote].sub(%r{^(\w+://)?([^/:]+:)?(//\w*/)?(\w*/)*}, ""), ".git")
        base = "#{repo}-#{source[:revision][0, 12]}"
        __fx_source_dirs(Gem.path.map { |home| "#{home}/bundler/gems/#{base}" }, source[:glob], name)
      else
        full = [name, version, platform].compact.join("-")
        home = Gem.path.find { |dir| File.directory?("#{dir}/gems/#{full}") }
        home && Gem.__fx_require_paths("#{home}/specifications/#{full}.gemspec").map { |path| "#{home}/gems/#{full}/#{path}" }
      end
    end

    # The lib directory beside the gemspec NAME.gemspec of a path or git
    # source. A source in which the glob finds no gemspec is the gem itself.
    def __fx_source_dirs(dirs, glob, name)
      specs = dirs.flat_map do |dir|
        Dir.glob(glob || "{,*,*/*}.gemspec", base: dir).map { |file| File.expand_path(file, dir) }
      end
      if specs.empty?
        home = dirs.find { |dir| File.directory?("#{dir}/lib") }
        return home && ["#{home}/lib"]
      end
      spec = specs.find { |file| File.basename(file) == "#{name}.gemspec" }
      spec && ["#{File.dirname(spec)}/lib"]
    end

    # The variants of a gem that run here: the builds for this platform,
    # then the one for each platform.
    def __fx_by_platform(variants, local)
      variants.select { |gem| gem[2] && Gem::Platform.new(gem[2]) === local } + variants.reject { |gem| gem[2] }
    end

    def __fx_setup
      return if Gem.__fx_compiled?
      # (Bundler.require takes these paths, also after a chdir of the program)
      gemfile = @__fx_found = __fx_gemfile or return
      lock = ENV["BUNDLE_LOCKFILE"].to_s
      lock = File.basename(gemfile) == "gems.rb" ? gemfile.sub(/rb\z/, "locked") : "#{gemfile}.lock" if lock.empty?
      @__fx_lockfile = lock
      return unless File.file?(lock)
      local = Gem::Platform.new(Gem.__fx_platform__)
      dirs = {}
      missing = []
      absent = []
      names = {}
      @__fx_nolib = {}
      @__fx_unlisted = {}
      @__fx_full = {}
      @__fx_roots = {}
      __fx_locked(lock).each do |name, variants|
        usable = __fx_by_platform(variants, local)
        next if usable.empty?
        names[name] = true
        found = usable.find { |gem| dirs[name] = __fx_lib_dirs(File.dirname(gemfile), *gem) }
        if found
          @__fx_full[name] = found[0, 3].compact.join("-")
          @__fx_roots[name] = File.dirname(dirs[name].first) if found[3][:type] != "GEM" && dirs[name].first
        end
        # (a folder with a newline in its path has no place in the list)
        if found && (dir = dirs[name].find { |d| d.include?("\n") })
          @__fx_unlisted[name] = dir
          dirs[name] = []
        end
        # (for Gem.loaded_specs: a path: or git: gem is in no gem directory)
        dirs[name].each { |dir| (Gem.__fx_source_gems[File.expand_path(dir)] ||= []) << [name, found[1]] } if found && found[3][:type] != "GEM"
        next if found && dirs[name].any? { |dir| found[3][:type] == "GEM" || File.directory?(dir) }
        next if Gem.__fx_library?(name) || Gem.__fx_library?(name.tr("-", "/"))
        missing << "#{name}-#{usable[0][1]}"
        # A path or git gem with no lib/ is there, with nothing to load from.
        if !found
          absent << name
        elsif (lib = dirs[name].first)
          @__fx_nolib[name] = File.dirname(lib)
        end
      end
      # (a gem that the lock has for another platform alone is not in names)
      @__fx_names = names
      dirs.compact!
      @__fx_dirs = dirs
      @__fx_missing = absent
      paths = dirs.values.flatten
      Gem.__fx_lock__(paths.join("\n"), missing.sort.join(", "))
    end
  end

  __fx_setup
end
