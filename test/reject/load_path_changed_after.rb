# The loaded file requires a name that a directory added after the load has too.
$:.unshift "#{__dir__}/load_path_changed_after_lib/a"
load "#{__dir__}/load_path_changed_after_lib/child.rb"
$:.unshift "#{__dir__}/load_path_changed_after_lib/b"
