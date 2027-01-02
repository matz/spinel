# Gem.loaded_specs: the gems whose lib directory the program has, and those of
# the lock after bundler/setup. The gem directory and the Gemfile of the test
# are those of the processes it starts.
require "tmpdir"
require "fileutils"
require "rbconfig"

Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  write = lambda do |path, text|
    FileUtils.mkdir_p(File.dirname("#{dir}/#{path}"))
    File.write("#{dir}/#{path}", text)
  end
  gem = lambda do |name, version, paths: ["lib"], platform: "ruby"|
    full = [name, version, *(platform unless platform == "ruby")].join("-")
    paths.each { |path| write.("home/gems/#{full}/#{path}/#{name}.rb", "") }
    write.("home/specifications/#{full}.gemspec", <<~SPEC)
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
  gem.("fxone", "1.2.0")
  gem.("fxone", "1.10.0")
  gem.("fxdeep", "2.0.0", paths: ["src/deep", "ext"])
  gem.("fxshut", "1.0.0")
  gem.("fxgone", "1.0.0")
  local = RUBY_ENGINE == "spinel" ? Gem::Platform.new(Gem.__fx_platform__) : Gem::Platform.local
  gem.("fxplat", "1.0.0", platform: local.os == "darwin" ? "#{local.cpu}-darwin" : local.to_s)
  # a stub line with nothing on it names no gem
  write.("home/gems/fxnil-1.0.0/lib/fxnil.rb", "")
  write.("home/specifications/fxnil-1.0.0.gemspec", "# -*- encoding: utf-8 -*-\n# stub:  \nGem::Specification.new { |s| s.name = \"fxnil\"; s.version = \"1.0.0\"; s.summary = \"t\"; s.authors = [\"t\"] }\n")
  write.("home/gems/fxbare-1.0.0/lib/fxbare_file.rb", "")

  show = <<~'RUBY'
    def show
      specs = Gem.loaded_specs.select { |name, _| name.start_with?("fx") }
      p specs.keys.sort
      specs.sort.each do |name, s|
        next if name == "fxmine"
        rel = ->(path) { path.delete_prefix(ARGV[0]) }
        p [s.name, s.version.to_s, s.full_name, s.platform.to_s, rel.(s.gem_dir), rel.(s.full_gem_path),
           s.require_paths, s.full_require_paths.map(&rel), s.metadata]
      end
    end
  RUBY
  env = { "GEM_HOME" => "#{dir}/home", "GEM_PATH" => "#{dir}/home", "RUBYOPT" => nil, "RUBYLIB" => nil }
  run = lambda do |script, extra = {}, options = []|
    IO.popen([env.merge(extra), RbConfig.ruby, *options, "-e", show + script, "#{dir}/"], chdir: dir, &:read)
  end

  puts run.(<<~'RUBY')
    show
    require "fxone"
    show
    Gem.loaded_specs["fxmine"] = Gem::Specification.new("fxmine", "0.1")
    require "fxdeep"
    $LOAD_PATH.unshift("#{ARGV[0]}home/gems/fxbare-1.0.0/lib")
    show
    p Gem.loaded_specs["fxone"].version >= Gem::Version.new("1.9")
    p Gem.loaded_specs["fxmine"].version.to_s
    p Gem.loaded_specs["fxnone"]&.version
    require "fxplat"
    $LOAD_PATH.unshift("#{ARGV[0]}home/gems/fxnil-1.0.0/lib")
    show
    held = Gem.loaded_specs
    Gem.loaded_specs.delete("fxmine")
    p held.equal?(Gem.loaded_specs), held.key?("fxmine")
  RUBY

  # path: and git: gems, one with no Ruby file
  rev = "0123456789abcdef0123456789abcdef01234567"
  { "app/parts/fxpath" => "fxpath", "app/parts/fxempty" => "fxempty",
    "home/bundler/gems/fxgit-#{rev[0, 12]}" => "fxgit" }.each do |place, name|
    write.("#{place}/#{name}.gemspec", "Gem::Specification.new { |s| s.name = #{name.dump}; s.version = \"0.3.0\"; " \
                                       "s.summary = \"t\"; s.authors = [\"t\"] }\n")
    FileUtils.mkdir_p("#{dir}/#{place}/lib")
    write.("#{place}/lib/#{name}.rb", "") unless name == "fxempty"
  end

  # two path: gems in one directory
  %w[fxmono_a fxmono_b].each do |name|
    write.("app/parts/multi/#{name}.gemspec", "Gem::Specification.new { |s| s.name = #{name.dump}; s.version = \"0.3.0\"; " \
                                              "s.summary = \"t\"; s.authors = [\"t\"] }\n")
    write.("app/parts/multi/lib/#{name}.rb", "")
  end

  write.("app/Gemfile", <<~RUBY)
    source "https://rubygems.org"
    gem "fxone", "1.2.0"
    gem "fxdeep"
    gem "fxgone", group: :test
    gem "fxpath", path: "parts/fxpath"
    gem "fxmono_a", path: "parts/multi"
    gem "fxmono_b", path: "parts/multi"
    gem "fxempty", path: "parts/fxempty", group: :test
    gem "fxgit", git: "https://example.com/fx/fxgit.git"
  RUBY
  write.("app/Gemfile.lock", <<~LOCK)
    GIT
      remote: https://example.com/fx/fxgit.git
      revision: #{rev}
      specs:
        fxgit (0.3.0)

    PATH
      remote: parts/fxempty
      specs:
        fxempty (0.3.0)

    PATH
      remote: parts/multi
      specs:
        fxmono_a (0.3.0)
        fxmono_b (0.3.0)

    PATH
      remote: parts/fxpath
      specs:
        fxpath (0.3.0)

    GEM
      remote: https://rubygems.org/
      specs:
        fxdeep (2.0.0)
        fxgone (1.0.0)
        fxone (1.2.0)

    PLATFORMS
      ruby

    DEPENDENCIES
      fxdeep
      fxempty!
      fxgit!
      fxgone
      fxmono_a!
      fxmono_b!
      fxone (= 1.2.0)
      fxpath!
  LOCK
  puts run.("require \"fxone\"\nrequire \"fxdeep\"\nrequire \"fxpath\"\nrequire \"fxgit\"\nrequire \"fxmono_a\"\nshow\n",
            { "BUNDLE_GEMFILE" => "#{dir}/app/Gemfile", "BUNDLE_WITHOUT" => "test" }, ["-rbundler/setup"])

  # every installed gem of the lock, required or not
  puts run.("show\n", { "BUNDLE_GEMFILE" => "#{dir}/app/Gemfile" }, ["-rbundler/setup"])

  # CRuby raises for a gemspec that it cannot read. Here the gem is left out.
  if RUBY_ENGINE == "spinel"
    File.chmod(0, "#{dir}/home/specifications/fxshut-1.0.0.gemspec")
    out = run.('$LOAD_PATH.unshift("#{ARGV[0]}home/gems/fxshut-1.0.0/lib"); show')
    abort out unless out == "[]\n"
  end
end
