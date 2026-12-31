# bundler/setup: the versions of the gems that Gemfile.lock names. The gem
# directory and the Gemfile of the test are those of the processes it starts.
require "tmpdir"
require "fileutils"
require "rbconfig"

Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  write = lambda do |path, text|
    FileUtils.mkdir_p(File.dirname("#{dir}/#{path}"))
    File.write("#{dir}/#{path}", text)
  end
  spec = lambda do |name, version, platform, paths, deps|
    <<~SPEC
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
        #{deps.map { |d| "s.add_dependency #{d.dump}" }.join("\n  ")}
      end
    SPEC
  end
  gem = lambda do |name, version, platform: "ruby", paths: ["lib"], deps: []|
    full = [name, version, *(platform unless platform == "ruby")].join("-")
    paths.each { |path| write.("home/gems/#{full}/#{path}/#{name}.rb", "puts #{"#{full} #{path}".dump}\n") }
    write.("home/specifications/#{full}.gemspec", spec.(name, version, platform, paths, deps))
  end
  # (Gem::Platform.local of Fluxpinel has no musl, and aarch64 for the arm64 of an Apple computer)
  local = RUBY_ENGINE == "spinel" ? Gem::Platform.new(Gem.__fx_platform__) : Gem::Platform.local
  here = local.os == "darwin" ? "#{local.cpu}-darwin" : local.to_s

  gem.("fxone", "1.2.0", deps: ["fxdep"])
  gem.("fxone", "1.10.0")
  gem.("fxdep", "0.3.1")
  gem.("fxdep", "0.4.0")
  gem.("fxdeep", "2.0.0", paths: ["src/deep"])
  gem.("fxdeep", "2.1.0", paths: ["src/deep"])
  gem.("fxpre", "3.0.0.rc1")
  gem.("fxpre", "3.0.0")
  gem.("fxplat", "1.0.0")
  gem.("fxplat", "1.0.0", platform: here)
  gem.("fxplat", "1.0.0", platform: "x86-mswin32")
  gem.("fxout", "1.0.0")

  write.("app/parts/fxpath/part/fxpath.gemspec", spec.("fxpath", "0.1.0", "ruby", ["lib"], []))
  write.("app/parts/fxpath/part/lib/fxpath.rb", "puts 'fxpath of a path'\n")
  rev = "0123456789abcdef0123456789abcdef01234567"
  write.("home/bundler/gems/fxgit-#{rev[0, 12]}/fxgit.gemspec", spec.("fxgit", "0.2.0", "ruby", ["lib"], []))
  write.("home/bundler/gems/fxgit-#{rev[0, 12]}/lib/fxgit.rb", "puts 'fxgit of a revision'\n")

  write.("app/Gemfile", <<~RUBY)
    source "https://rubygems.org"
    gem "fxone"
    gem "fxdeep"
    gem "fxpre"
    gem "fxplat"
    gem "fxpath", path: "parts/fxpath"
    gem "fxgit", git: "https://example.com/fx/fxgit.git"
  RUBY
  lock = <<~LOCK
    GIT
      remote: https://example.com/fx/fxgit.git
      revision: #{rev}
      specs:
        fxgit (0.2.0)

    PATH
      remote: parts/fxpath
      specs:
        fxpath (0.1.0)

    GEM
      remote: https://rubygems.org/
      specs:
        fxdeep (2.0.0)
        fxdep (0.3.1)
        fxone (1.2.0)
          fxdep
        fxplat (1.0.0)
        fxplat (1.0.0-#{here})
        fxplat (1.0.0-x86-mswin32)
        fxpre (3.0.0.rc1)

    PLATFORMS
      #{here}
      ruby
      x86-mswin32

    DEPENDENCIES
      fxdeep
      fxgit!
      fxone
      fxpath!
      fxplat
      fxpre

    BUNDLED WITH
       4.0.10
  LOCK
  write.("app/Gemfile.lock", lock)
  write.("app/sub/keep", "")

  # gemspecs that the glob of the source finds, beside a lib that is no gem
  write.("deep/repo/lib/fxglob.rb", "puts 'no gem'\n")
  write.("deep/repo/top.gemspec", spec.("fxtop", "0.1.0", "ruby", ["lib"], []))
  write.("deep/repo/gems/a/fxglob.gemspec", spec.("fxglob", "0.1.0", "ruby", ["lib"], []))
  write.("deep/repo/gems/a/lib/fxglob.rb", "puts 'fxglob of a glob'\n")
  FileUtils.cp_r("#{dir}/deep/repo", "#{dir}/home/bundler/gems/fxrepo-#{rev[0, 12]}")
  write.("home/bundler/gems/fxrepo-#{rev[0, 12]}/gems/b/c/fxgitglob.gemspec", spec.("fxgitglob", "0.1.0", "ruby", ["lib"], []))
  write.("home/bundler/gems/fxrepo-#{rev[0, 12]}/gems/b/c/lib/fxgitglob.rb", "puts 'fxgitglob of a glob'\n")
  write.("deep/Gemfile", <<~RUBY)
    gem "fxglob", path: "repo", glob: "gems/*/*.gemspec"
    gem "fxgitglob", git: "https://example.com/fx/fxrepo.git", glob: "gems/*/*/*.gemspec"
  RUBY
  write.("deep/Gemfile.lock", <<~LOCK)
    GIT
      remote: https://example.com/fx/fxrepo.git
      revision: #{rev}
      glob: gems/*/*/*.gemspec
      specs:
        fxgitglob (0.1.0)

    PATH
      remote: repo
      glob: gems/*/*.gemspec
      specs:
        fxglob (0.1.0)

    PLATFORMS
      ruby

    DEPENDENCIES
      fxgitglob!
      fxglob!

    BUNDLED WITH
       4.0.10
  LOCK

  # a path with the separator of a list of paths (Windows has no such names)
  unless Gem.win_platform?
    write.("colon/Gemfile", "gem 'fxcolon', path: 'a:b'\n")
    write.("colon/a:b/fxcolon.gemspec", spec.("fxcolon", "1.0.0", "ruby", ["lib"], []))
    write.("colon/a:b/lib/fxcolon.rb", "puts 'fxcolon of a:b'\n")
    write.("colon/Gemfile.lock", <<~LOCK)
      PATH
        remote: a:b
        specs:
          fxcolon (1.0.0)

      PLATFORMS
        ruby

      DEPENDENCIES
        fxcolon!

      BUNDLED WITH
         4.0.10
    LOCK
  end

  # programs with a Prism of their own, and a path gem in the lock
  write.("own/Gemfile", "gem 'fxown', path: 'fxown'\n")
  write.("own/fxown/fxown.gemspec", spec.("fxown", "1.0.0", "ruby", ["lib"], []))
  write.("own/fxown/lib/fxown.rb", "puts 'fxown of a path'\n")
  write.("own/Gemfile.lock", <<~LOCK)
    PATH
      remote: fxown
      specs:
        fxown (1.0.0)

    PLATFORMS
      ruby

    DEPENDENCIES
      fxown!

    BUNDLED WITH
       4.0.10
  LOCK

  # path gems with no gemspec
  write.("plain/Gemfile", <<~RUBY)
    gem "fxbare", "1.0", path: "fxbare"
    gem "fxmiss", "1.0", path: "fxmiss", glob: "missing/*.gemspec"
  RUBY
  write.("plain/fxmiss/lib/fxmiss.rb", "puts 'fxmiss of a path'\n")
  write.("plain/fxbare/lib/fxbare.rb", "puts 'fxbare of a path'\n")
  write.("plain/Gemfile.lock", <<~LOCK)
    PATH
      remote: fxbare
      specs:
        fxbare (1.0)

    PATH
      remote: fxmiss
      glob: missing/*.gemspec
      specs:
        fxmiss (1.0)

    PLATFORMS
      ruby

    DEPENDENCIES
      fxbare (= 1.0)!
      fxmiss (= 1.0)!

    BUNDLED WITH
       4.0.10
  LOCK
  # git remotes and the folders of their checkouts
  remotes = {
    "fxga" => ["git@host:fxga.git", "fxga"], "fxgb" => ["git@example.com:fx/fxgb.git", "fxgb"],
    "fxgc" => ["https://example.com/a-b/fxgc", "fxgc"], "fxgd" => ["ssh://git@example.com:22/fx/my.fxgd.git", "my.fxgd"],
  }
  remotes.each do |name, (_, folder)|
    write.("home/bundler/gems/#{folder}-#{rev[0, 12]}/#{name}.gemspec", spec.(name, "1.0.0", "ruby", ["lib"], []))
    write.("home/bundler/gems/#{folder}-#{rev[0, 12]}/lib/#{name}.rb", "puts 'the checkout of #{name}'\n")
  end
  write.("remotes/Gemfile", remotes.map { |name, (uri, _)| "gem #{name.dump}, git: #{uri.dump}\n" }.join)
  write.("remotes/Gemfile.lock", remotes.map { |name, (uri, _)| <<~SOURCE }.join + <<~LOCK)
    GIT
      remote: #{uri}
      revision: #{rev}
      specs:
        #{name} (1.0.0)

  SOURCE
    PLATFORMS
      ruby

    DEPENDENCIES
    #{remotes.keys.map { |name| "  #{name}!" }.join("\n")}

    BUNDLED WITH
       4.0.10
  LOCK

  # the copy of a path gem that vendor/cache has
  write.("cache/Gemfile", "gem 'fxkept', path: '../kept/fxkept'\n")
  %w[kept cache/vendor/cache].each do |at|
    write.("#{at}/fxkept/fxkept.gemspec", spec.("fxkept", "1.0.0", "ruby", ["lib"], []))
    write.("#{at}/fxkept/lib/fxkept.rb", "puts 'fxkept of #{at}'\n")
  end
  write.("cache/Gemfile.lock", <<~LOCK)
    PATH
      remote: ../kept/fxkept
      specs:
        fxkept (1.0.0)

    PLATFORMS
      ruby

    DEPENDENCIES
      fxkept!

    BUNDLED WITH
       4.0.10
  LOCK

  # gems that this machine does not need: the lock names them all the same
  write.("some/gems.rb", <<~RUBY)
    source "https://rubygems.org"
    gem "fxone"
    gem "fxwin", platforms: %i[windows jruby]
    group :dev do
      gem "fxpre"
      %w[erb io-console json prism].each { |name| gem name }
    end
  RUBY
  write.("some/gems.locked", <<~LOCK)
    GEM
      remote: https://rubygems.org/
      specs:
        erb (0.0.1)
        fxdep (0.3.1)
        fxone (1.2.0)
          fxdep
        fxpre (2.0.0)
        fxwin (1.0.0)
        io-console (0.0.1)
        json (0.0.1)
        prism (0.0.1)

    PLATFORMS
      ruby

    DEPENDENCIES
      erb
      fxone
      fxpre
      fxwin
      io-console
      json
      prism

    BUNDLED WITH
       4.0.10
  LOCK
  write.("bare/Gemfile.lock", lock)
  write.("none/keep", "")
  write.("gone/Gemfile", "source 'https://rubygems.org'\ngem 'fxone'\n")
  write.("other.lock", <<~LOCK)
    GEM
      remote: https://rubygems.org/
      specs:
        fxdep (0.3.1)
        fxone (1.2.0)
          fxdep

    PLATFORMS
      ruby

    DEPENDENCIES
      fxone

    BUNDLED WITH
       4.0.10
  LOCK

  env = { "GEM_HOME" => "#{dir}/home", "GEM_PATH" => "#{dir}/home", "HOME" => dir, "RUBYOPT" => nil, "RUBYLIB" => nil }
  ENV.each_key { |k| env[k] = nil if k.start_with?("BUNDLE") }
  run = lambda do |title, at, script, more = {}, *options|
    puts "== #{title}"
    puts IO.popen([env.merge(more), RbConfig.ruby, *options, "-e", script, dir, chdir: "#{dir}/#{at}"], &:read)
    puts "exit #{$?.exitstatus}"
  end

  all = <<~RUBY
    %w[fxone fxdep fxdeep fxpre fxplat fxpath fxgit].each { |name| p require(name) }
    begin
      require "fxout"
    rescue LoadError => e
      p e.message
    end
    puts $LOAD_PATH.select { |d| d.start_with?(ARGV[0]) }.map { |d| d.delete_prefix(ARGV[0]) }.sort
  RUBY
  run.("the lock", "app", "p require('bundler/setup'), require('bundler/setup')\n#{all}")
  run.("with .rb", "app", "p require('bundler/setup.rb'), require('bundler/setup'), require('fxone')")
  run.("from a folder below", "app/sub", "require 'bundler/setup'\n#{all}")
  run.("-r", "app", all, {}, "-rbundler/setup")
  run.("BUNDLE_GEMFILE", "none", "require 'bundler/setup'\n#{all}", { "BUNDLE_GEMFILE" => "#{dir}/app/Gemfile" })
  run.("no bundler/setup", "app", "require 'fxone'; p defined?(Bundler)")
  run.("BUNDLE_GEMFILE alone", "app", "require 'fxone'", { "BUNDLE_GEMFILE" => "#{dir}/app/Gemfile" })
  run.("a lock with no Gemfile", "bare", "p require('bundler/setup'), require('fxone')")
  run.("Gem.find_files", "app", <<~RUBY)
    require "bundler/setup"
    puts Gem.find_files("fx{one,dep,deep,out}").map { |f| f.delete_prefix(ARGV[0]) }.sort
  RUBY
  run.("BUNDLE_LOCKFILE", "gone", "require 'bundler/setup'; p require('fxone')", { "BUNDLE_LOCKFILE" => "#{dir}/other.lock" })
  run.("git remotes", "remotes", "require 'bundler/setup'; %w[fxga fxgb fxgc fxgd].each { |name| p require(name) }")
  run.("vendor/cache", "cache", "require 'bundler/setup'; p require('fxkept')")
  run.("gems that are not installed", "some", <<~RUBY, { "BUNDLE_WITHOUT" => "dev" })
    p require("bundler/setup")
    require "fxone"
    %w[fxwin fxpre].each do |name|
      require name
    rescue LoadError => e
      p e.message.lines.first.chomp, e.path
    end
    %w[json erb io/console prism].each { |name| require name }
    p JSON.generate([1]), ERB.new("<%= 1 + 1 %>").result, IO.respond_to?(:console), Prism.parse("1").errors
  RUBY
  run.("a glob", "deep", "require 'bundler/setup'; p require('fxglob'), require('fxgitglob')")
  if Gem.win_platform?
    puts "== a colon in a path: not on Windows"
  else
    run.("a colon in a path", "colon", <<~RUBY)
      require "bundler/setup"
      p require("fxcolon"), Gem.find_files("fxcolon").map { |f| f.delete_prefix(ARGV[0]) }
    RUBY
  end
  run.("a class Prism after the setup", "own", "require 'bundler/setup'; p defined?(Prism); class Prism; def self.parse = 7; end; p Prism.parse, require('fxown')")
  run.("a Prism before the setup", "own", "Prism = 5; require 'bundler/setup'; p Prism, require('fxown')")
  run.("a module Prism before the setup", "own", "module Prism; def self.parse(text) = 9; end; require 'bundler/setup'; p Prism.parse(''), require('fxown')")
  run.("path gems with no gemspec", "plain", "require 'bundler/setup'; p require('fxbare'), require('fxmiss')")
  run.("no such Gemfile", "none", <<~RUBY, { "BUNDLE_GEMFILE" => "#{dir}/none/Gemfile" })
    begin
      require "bundler/setup"
    rescue StandardError => e
      p e.class, e.message.delete_prefix(ARGV[0]), e.class.superclass
    end
  RUBY
end
