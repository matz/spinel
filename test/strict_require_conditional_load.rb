# spinel: not-cruby -- exercises --strict-require with a missing require in a file only a conditional require loads
require "tmpdir"

dir = File.join(Dir.tmpdir, "spinel_strict_cond_#{Process.pid}")
Dir.mkdir(dir)
begin
  File.write(File.join(dir, "pack.rb"), <<~'RUBY')
    require "a_library_not_in_the_build"
    def pack(x) = x
  RUBY

  # 1. the file is loaded only when the branch runs
  untaken_rb = File.join(dir, "untaken.rb")
  File.write(untaken_rb, <<~'RUBY')
    def serializer(format)
      require_relative "pack" if format == :pack
      format
    end
    p serializer(:json)
  RUBY
  bin = File.join(dir, "untaken")
  ok = system("bin/spinel", "--strict-require", "-o", bin, untaken_rb, out: File::NULL, err: File::NULL)
  puts "untaken_build=#{ok}"
  puts IO.popen([bin], &:read)

  # 2. the branch runs: the require raises LoadError there
  taken_rb = File.join(dir, "taken.rb")
  File.write(taken_rb, <<~'RUBY')
    def serializer(format)
      require_relative "pack" if format == :pack
      format
    end
    begin
      serializer(:pack)
    rescue LoadError => e
      puts "LoadError #{e.message}"
    end
  RUBY
  bin = File.join(dir, "taken")
  ok = system("bin/spinel", "--strict-require", "-o", bin, taken_rb, out: File::NULL, err: File::NULL)
  puts "taken_build=#{ok}"
  puts IO.popen([bin], &:read)

  # 3. a file the program always loads still refuses at compile time
  always_rb = File.join(dir, "always.rb")
  File.write(always_rb, <<~'RUBY')
    require_relative "pack"
    p pack(1)
  RUBY
  bin = File.join(dir, "always")
  ok = system("bin/spinel", "--strict-require", "-o", bin, always_rb, out: File::NULL, err: File::NULL)
  puts "always_build=#{ok}"

  # 4. a file also loaded unconditionally, beside the conditional load, or through another file
  File.write(File.join(dir, "mid.rb"), <<~'RUBY')
    require_relative "pack"
    def mid(x) = [:mid, x]
  RUBY
  { "both" => 'require_relative "pack" if ENV["ZZ_SQ"]', "both2" => 'require_relative "mid" if ENV["ZZ_SQ"]' }.each do |name, first|
    rb = File.join(dir, "#{name}.rb")
    File.write(rb, "#{first}\nrequire_relative \"pack\"\np :done\n")
    ok = system("bin/spinel", "--strict-require", "-o", File.join(dir, name), rb, out: File::NULL, err: File::NULL)
    puts "#{name}_build=#{ok}"
  end
ensure
  Dir.children(dir).each { |f| File.delete(File.join(dir, f)) }
  Dir.rmdir(dir)
end
