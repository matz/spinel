# gem.rb -- Gem.path, and Gem.find_files over $LOAD_PATH and the gems on
# the disk.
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
end
