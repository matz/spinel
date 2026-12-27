# `::N = M` at the top level of each of several files
require_relative "mixin_const_path_files_lib/first"
require_relative "mixin_const_path_files_lib/second"
module ThirdM; def third = 3; end
Object::ThirdN = ThirdM
class ThirdC; include ThirdN; end
p FirstC.new.first, SecondC.new.second, ThirdC.new.third
