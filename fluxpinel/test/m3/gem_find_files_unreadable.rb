# Gem.find_files beside a gemspec that cannot be read. CRuby does not read
# specifications/default of a GEM_HOME, and raises for one in specifications.
require "tmpdir"
require "fileutils"
require "rbconfig"

Dir.mktmpdir do |dir|
  FileUtils.mkdir_p("#{dir}/specifications/default")
  FileUtils.mkdir_p("#{dir}/gems/fxread-1.0/lib/fxunread")
  File.write("#{dir}/gems/fxread-1.0/lib/fxunread/a.rb", "")
  File.write("#{dir}/specifications/fxread-1.0.gemspec", <<~SPEC)
    # -*- encoding: utf-8 -*-
    # stub: fxread 1.0 ruby lib

    Gem::Specification.new do |s|
      s.name = "fxread"
      s.version = "1.0"
      s.summary = "test"
      s.authors = ["test"]
      s.files = []
    end
  SPEC
  File.symlink("#{dir}/none", "#{dir}/specifications/default/fxgone-1.0.gemspec")
  Dir.mkdir("#{dir}/specifications/default/fxdir-1.0.gemspec")
  File.write("#{dir}/specifications/default/fxempty-1.0.gemspec", "")

  script = <<~RUBY
    begin
      p Gem.find_files("fxunread/*").map { |f| File.basename(f) }
    rescue SystemCallError => e
      p e.class
    end
  RUBY
  env = { "GEM_HOME" => dir, "GEM_PATH" => dir, "RUBYOPT" => nil, "RUBYLIB" => nil }
  puts IO.popen([env, RbConfig.ruby, "-e", script], &:read)
  # a gem directory written with a slash at the end, or with two
  ["#{dir}/", "#{File.dirname(dir)}//#{File.basename(dir)}"].each do |root|
    puts IO.popen([env.merge("GEM_HOME" => root, "GEM_PATH" => root), RbConfig.ruby, "-e", script], &:read)
  end
  File.symlink("#{dir}/none", "#{dir}/specifications/fxlost-1.0.gemspec")
  puts IO.popen([env, RbConfig.ruby, "-e", script], &:read)
end
