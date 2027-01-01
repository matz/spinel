# Bundler.require: the gems of the groups of the Gemfile. CRuby's Bundler
# reads the Gemfile here. Fluxpinel reads the file that `xpin bundle` writes.
require "tmpdir"
require "fileutils"
require "rbconfig"

Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  write = lambda do |path, text|
    FileUtils.mkdir_p(File.dirname("#{dir}/#{path}"))
    File.write("#{dir}/#{path}", text)
  end
  names = []
  gem = lambda do |name, files = { "#{name}.rb" => "puts 'load #{name}'\n" }|
    names << name
    write.("gems/#{name}/#{name}.gemspec", <<~SPEC)
      Gem::Specification.new do |s|
        s.name = #{name.dump}
        s.version = "1.0"
        s.summary = "test"
        s.authors = ["test"]
        s.files = []
      end
    SPEC
    files.each { |path, text| write.("gems/#{name}/lib/#{path}", text) }
  end

  gem.("fxb")
  gem.("fxa")
  gem.("fxd-ash", { "fxd/ash.rb" => "puts 'load fxd/ash'\n" })
  gem.("fxnofile", { "other.rb" => "" })
  gem.("fxoff")
  gem.("fxxy", { "x/y.rb" => "puts 'load x/y'\n", "x/z.rb" => "puts 'load x/z'\n" })
  gem.("fxtrue")
  gem.("fxwin")
  gem.("fxtwo")
  gem.("fxdev")
  gem.("fxin", { "fxin.rb" => "require 'fx_nowhere'\n" })
  gem.("fxerr", { "fxerr.rb" => "raise ArgumentError, 'boom'\n" })
  gem.("fxnoname", { "other2.rb" => "" })

  write.("app/Gemfile", <<~RUBY)
    gem "fxb", path: "../gems/fxb"
    gem "fxa", path: "../gems/fxa"
    gem "fxd-ash", path: "../gems/fxd-ash"
    gem "fxnofile", path: "../gems/fxnofile"
    gem "fxoff", require: false, path: "../gems/fxoff"
    gem "fxxy", require: ["x/y", "x/z"], path: "../gems/fxxy"
    gem "fxtrue", require: true, path: "../gems/fxtrue"
    gem "fxwin", platforms: :windows, path: "../gems/fxwin"
    group :development, :test do
      gem "fxtwo", path: "../gems/fxtwo"
    end
    gem "fxdev", group: :development, path: "../gems/fxdev"
    gem "fxin", group: :inner, path: "../gems/fxin"
    gem "fxerr", group: :err, path: "../gems/fxerr"
    gem "fxnoname", group: :noname, require: true, path: "../gems/fxnoname"
  RUBY
  sources = names.sort.map { |name| "PATH\n  remote: ../gems/#{name}\n  specs:\n    #{name} (1.0)\n\n" }.join
  write.("app/Gemfile.lock", <<~LOCK)
    #{sources.chomp}

    PLATFORMS
      ruby

    DEPENDENCIES
    #{names.sort.map { |name| "  #{name}!" }.join("\n")}

    BUNDLED WITH
       4.0.10
  LOCK
  FileUtils.cp_r("#{dir}/app", "#{dir}/named")
  File.rename("#{dir}/named/Gemfile", "#{dir}/named/Gemfile.other")
  File.rename("#{dir}/named/Gemfile.lock", "#{dir}/named/Gemfile.other.lock")
  write.("app/sub/keep", "")
  write.("other/Gemfile", %(gem "fxa", path: "../gems/fxa", group: :test\n))
  write.("other/Gemfile.lock", <<~LOCK)
    PATH
      remote: ../gems/fxa
      specs:
        fxa (1.0)

    PLATFORMS
      ruby

    DEPENDENCIES
      fxa!

    BUNDLED WITH
       4.0.10
  LOCK
  write.("none/keep", "")

  env = { "RUBYOPT" => nil, "RUBYLIB" => nil }
  ENV.each_key { |k| env[k] = nil if k.start_with?("BUNDLE") }
  if RUBY_ENGINE == "spinel"
    system(env, RbConfig.ruby, "bundle", chdir: "#{dir}/app", out: File::NULL) or abort "xpin bundle"
    system(env, RbConfig.ruby, "bundle", chdir: "#{dir}/other", out: File::NULL) or abort "xpin bundle"
    other = { "BUNDLE_GEMFILE" => "#{dir}/named/Gemfile.other" }
    system(env.merge(other), RbConfig.ruby, "bundle", chdir: "#{dir}/named", out: File::NULL) or abort "xpin bundle"
  end

  run = lambda do |title, script, more = {}, at = "app", *options|
    puts "== #{title}"
    puts IO.popen([env.merge(more), RbConfig.ruby, *options, "-e", script, chdir: "#{dir}/#{at}"], &:read)
    puts "exit #{$?.exitstatus}"
  end
  setup = "require 'bundler/setup'\n"

  run.("no arguments", "#{setup}Bundler.require")
  run.(":default", "#{setup}Bundler.require(:default)")
  run.("two groups, a Symbol and a String", "#{setup}Bundler.require(:default, 'development')")
  run.("one group of a gem in two", "#{setup}Bundler.require(:test)")
  run.("no such group", "#{setup}Bundler.require(:nope); puts 'done'")
  run.("two calls", "#{setup}Bundler.require(:test); Bundler.require(:test, :development); puts 'done'")
  %w[inner err noname].each do |group|
    run.("an error in #{group}", <<~RUBY)
      #{setup}
      begin
        Bundler.require(:#{group})
      rescue Bundler::GemRequireError => e
        puts e.message.lines.first
        p e.orig_exception.class, Bundler::GemRequireError.superclass
      end
    RUBY
  end
  run.("an Array as one group", "#{setup}begin; Bundler.require([:test]); rescue NoMethodError => e; p e.name; end")
  run.("-rbundler/setup", "Bundler.require(:test)", {}, "app", "-rbundler/setup")
  run.("a chdir after bundler/setup", "#{setup}Dir.chdir('/'); Bundler.require(:test)")
  run.("a chdir to another application", "#{setup}Dir.chdir('../other'); Bundler.require(:test)")
  run.("a relative BUNDLE_GEMFILE and a chdir", "#{setup}ENV.delete('BUNDLE_GEMFILE'); Dir.chdir('/'); Bundler.require(:test)",
       { "BUNDLE_GEMFILE" => "Gemfile" })
  run.("from a folder below", "#{setup}Bundler.require(:test)", {}, "app/sub")
  run.("BUNDLE_GEMFILE", "#{setup}Bundler.require(:test)", { "BUNDLE_GEMFILE" => "#{dir}/named/Gemfile.other" }, "none")
end
