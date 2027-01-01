# The loaded file is the first to read a constant that an autoload names.
autoload :ZzA, "#{__dir__}/load_beside_autoload_lib/a.rb"
load "#{__dir__}/load_beside_autoload_lib/b.rb"
