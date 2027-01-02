# CRuby calls the program's downcase, which names another file.
class String
  def downcase = "#{__dir__}/load_path_null_byte.rb"
end
load "#{__dir__}/load_path_hidden_lib/a/zz_hidden.rb".downcase
