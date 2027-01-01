# A directory added under a condition may hold another file of the name.
$LOAD_PATH << "#{__dir__}/load_path_hidden_lib/a"
$LOAD_PATH.unshift "#{__dir__}/load_path_hidden_lib/b" if ENV["ZZ_B"]
load "zz_hidden.rb"
