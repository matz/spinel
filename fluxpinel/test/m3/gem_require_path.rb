# require of a file of a gem whose require paths are not lib alone. The gem
# directory of the test comes from the process it starts.
require "tmpdir"
require "fileutils"
require "rbconfig"

Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  gem = lambda do |name, version, paths|
    paths.each do |path|
      into = "#{dir}/gems/#{name}-#{version}/#{path}/#{name}"
      FileUtils.mkdir_p(into)
      File.write("#{into}/#{File.basename(path)}.rb", "puts #{"#{name} #{version} #{path}".dump}\n")
    end
    FileUtils.mkdir_p("#{dir}/specifications")
    File.write("#{dir}/specifications/#{name}-#{version}.gemspec", <<~SPEC)
      # -*- encoding: utf-8 -*-
      # stub: #{name} #{version} ruby #{paths.join("\0")}

      Gem::Specification.new do |s|
        s.name = #{name.dump}
        s.version = #{version.dump}
        s.require_paths = #{paths.inspect}
        s.summary = "test"
        s.authors = ["test"]
        s.files = []
      end
    SPEC
  end
  gem.("fxdeep", "1.9.0", ["lib/deep"])
  gem.("fxdeep", "1.10.0", ["lib/deep"])
  gem.("fxtwo", "2.0", ["lib", "ext"])
  script = <<~RUBY
    p require("fxdeep/deep"), require("fxdeep/deep.rb")
    p $LOAD_PATH.include?(ARGV[0] + "/gems/fxdeep-1.10.0/lib/deep")
    p require("fxtwo/lib"), require("fxtwo/ext")
    begin
      require "fxdeep/none"
    rescue LoadError => e
      p e.message
    end
  RUBY
  env = { "GEM_HOME" => dir, "GEM_PATH" => dir, "RUBYOPT" => nil, "RUBYLIB" => nil }
  puts IO.popen([env, RbConfig.ruby, "-e", script, dir], &:read)
end
