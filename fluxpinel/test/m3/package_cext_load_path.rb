# the LoadError of the declarations of a C extension has the name that the
# require or the load gave as its path, as the LoadError of a missing file
# does; CRuby runs such a file as Ruby, so the expected output is kept
require "tmpdir"
require "fileutils"

def path_of
  yield
  "loaded"
rescue LoadError => e
  [e.path.delete_prefix(ENV["GEM_HOME"].to_s), e.message.include?("C extension")]
end

# (the directories of the gems are read once, at the first require that needs them)
Dir.mktmpdir do |tmp|
  dir = File.realpath(tmp)
  lib = "#{dir}/gems/cext_demo-1.0/lib"
  FileUtils.mkdir_p(lib)
  File.write("#{lib}/cext_demo.rb", "# Generated C extension declarations\n")
  ENV["GEM_HOME"] = dir
  p path_of { require "racc/cparse" }
  p path_of { require "racc/cparse" }
  p path_of { require "racc/no_such_file" }

  # found through the gem, then through $LOAD_PATH
  p path_of { require "cext_demo" }
  p path_of { require "cext_demo" }
  p path_of { require "#{lib}/cext_demo" }
  p path_of { require "#{lib}/cext_demo.rb" }
  p path_of { require_relative "#{lib}/cext_demo" }
  p path_of { load "#{lib}/cext_demo.rb" }
  p $LOADED_FEATURES.grep(/cext_demo|cparse/)
end
