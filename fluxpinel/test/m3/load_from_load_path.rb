# load("a/b.rb") finds the file in $LOAD_PATH, then in the working directory;
# a path that starts with ./ is of the working directory alone.
require "tmpdir"
Dir.mktmpdir do |d|
  Dir.mkdir("#{d}/lib")
  Dir.mkdir("#{d}/lib/sub")
  Dir.mkdir("#{d}/cwd")
  File.write("#{d}/lib/sub/one.rb", "puts 'one from the load path'; $n = $n.to_i + 1\n")
  File.write("#{d}/lib/both.rb", "puts 'both from the load path'\n")
  File.write("#{d}/cwd/both.rb", "puts 'both from the directory'\n")
  File.write("#{d}/cwd/here.rb", "puts 'here'\n")
  $LOAD_PATH.unshift("#{d}/lib")
  Dir.chdir("#{d}/cwd") do
    p load("sub/one.rb"), load("sub/one.rb"), $n
    p load("both.rb"), load("./both.rb"), load("here.rb"), load("sub/one.rb", true)
    %w[sub/one ./sub/one.rb nope.rb].each do |f|
      load(f)
    rescue LoadError => e
      puts e.message
    end
  end
end
# what is no readable file in an entry is passed over, and the error has the name as given
Dir.mktmpdir do |root|
  root = File.realpath(root)
  Dir.chdir(root) do
    %w[one two one/tool one/later one/only].each { |d| Dir.mkdir(d) }
    File.write("tool", "puts :cwd")
    File.write("two/later", "puts :two")
    File.write("two/secret.rb", "puts :readable")
    File.write("one/secret.rb", "puts :secret")
    File.chmod(0, "one/secret.rb")
    File.write("one/a.rb", "puts :a")
    $LOAD_PATH.unshift("#{root}/one", "#{root}/two")
    ["tool", "later", "a.rb", "a.rb/", "only", "", ".", "..", "a.rb\0b", "\0", "missing.rb"].each do |name|
      [false, true].each do |wrap|
        load(name, wrap)
      rescue LoadError, ArgumentError => e
        p e.class, e.message
      end
    end
    load("secret.rb") unless Process.euid == 0
    $LOAD_PATH.shift(2)
  end
end
