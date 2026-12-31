# bundler/setup -- the versions of the gems that Gemfile.lock names.
#
# The lock is that of the Gemfile of BUNDLE_GEMFILE, or of the first one
# from the current directory upward. After this file a require takes a gem
# of the lock and no other (fx_gem_lib_find of src/load.c). CRuby's Bundler
# writes the lock and installs the gems, and nothing here reads the Gemfile.
#
# The lock does not tell which of its gems this machine needs: a gem of a
# group that was left out, or of another platform, is in it too. A gem that
# is not installed is thus no error here. The LoadError of a later require
# names it.
require "rubygems"

module Bundler
  class BundlerError < StandardError; end
  class GemfileNotFound < BundlerError; end
  class LockfileError < BundlerError; end

  class << self
    private

    # A method of Bundler that is not here: the error names it. respond_to?
    # stays false.
    def method_missing(name, *args)
      raise NoMethodError.new("undefined method '#{name}' for module Bundler: Fluxpinel does not have Bundler.#{name}",
                              name, args, receiver: self)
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
      gemfile = __fx_gemfile or return
      lock = ENV["BUNDLE_LOCKFILE"].to_s
      lock = File.basename(gemfile) == "gems.rb" ? gemfile.sub(/rb\z/, "locked") : "#{gemfile}.lock" if lock.empty?
      return unless File.file?(lock)
      local = Gem::Platform.new(Gem.__fx_platform__)
      dirs = {}
      missing = []
      __fx_locked(lock).each do |name, variants|
        usable = __fx_by_platform(variants, local)
        next if usable.empty?
        found = usable.find { |gem| dirs[name] = __fx_lib_dirs(File.dirname(gemfile), *gem) }
        # (a folder with a newline in its path has no place in the list)
        dirs[name] = [] if found && dirs[name].any? { |dir| dir.include?("\n") }
        next if found && dirs[name].any? { |dir| found[3][:type] == "GEM" || File.directory?(dir) }
        next if Gem.__fx_library?(name) || Gem.__fx_library?(name.tr("-", "/"))
        missing << "#{name}-#{usable[0][1]}"
      end
      dirs.compact!
      paths = dirs.values.flatten
      Gem.__fx_lock__(paths.join("\n"), missing.sort.join(", "))
    end
  end

  __fx_setup
end
