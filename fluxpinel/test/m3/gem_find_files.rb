# Gem.find_files: the files of $LOAD_PATH, then those of the gems on the
# disk. The gem directory of the test comes from the process it starts.
require "tmpdir"
require "fileutils"
require "rbconfig"

Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  put = lambda do |path|
    FileUtils.mkdir_p(File.dirname("#{dir}/#{path}"))
    File.write("#{dir}/#{path}", "# #{path}\n")
  end
  put.("lib/fxfind/a_plugin.rb")
  put.("lib/fxfind/b_plugin.rb")
  put.("lib/fxfind/other.rb")
  put.("two/fxfind/a_plugin.rb")
  FileUtils.mkdir_p("#{dir}/lib/fxfind/dir_plugin.rb")

  $LOAD_PATH.unshift("#{dir}/lib", "#{dir}/two", "#{dir}/lib")
  show = ->(files) { files.map { |f| f.delete_prefix("#{dir}/") } }
  p show.(Gem.find_files("fxfind/*_plugin.rb")), show.(Gem.find_files("fxfind/other"))
  p show.(Gem.find_files("fxfind/a_plugin")), Gem.find_files("fxfind/none"), Gem.find_files("fxfind/*_plugin.rb", false)
  Gem.find_files("fxfind/*_plugin.rb").each { |f| p require(f) }

  # a gem directory: the newest version first, and the require paths of the
  # gemspec
  gem = lambda do |name, version, paths = ["lib"], platform: "ruby"|
    base = platform == "ruby" ? "#{name}-#{version}" : "#{name}-#{version}-#{platform}"
    paths.each { |path| put.("home/gems/#{base}/#{path}/fxfind/#{name}_plugin.rb") }
    FileUtils.mkdir_p("#{dir}/home/specifications")
    File.write("#{dir}/home/specifications/#{base}.gemspec", <<~SPEC)
      # -*- encoding: utf-8 -*-
      # stub: #{name} #{version} #{platform} #{paths.join("\0")}

      Gem::Specification.new do |s|
        s.name = #{name.dump}
        s.version = #{version.dump}
        s.platform = #{platform.dump}
        s.require_paths = #{paths.inspect}
        s.summary = "test"
        s.authors = ["test"]
        s.files = []
      end
    SPEC
  end
  gem.("fxb", "1.9.0")
  gem.("fxb", "1.10.0")
  gem.("fxb", "1.10.0.pre1")
  gem.("fxa", "2.0", ["lib/deep", "ext"])
  script = <<~RUBY
    files = Gem.find_files("fxfind/*_plugin.rb")
    puts files.map { |f| f.delete_prefix(ARGV[0]) }
    p Gem.find_files("fxfind/*_plugin.rb", false) == files
  RUBY
  env = { "GEM_HOME" => "#{dir}/home", "GEM_PATH" => "#{dir}/home", "RUBYOPT" => nil, "RUBYLIB" => nil }
  puts IO.popen([env, RbConfig.ruby, "-e", script, "#{dir}/"], &:read)
end
