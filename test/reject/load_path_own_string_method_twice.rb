# The second downcase is the one that CRuby calls.
class String
  def downcase = "load_path_hidden_lib"
  def downcase = "zz"
end
load File.join(__dir__, "LOAD_PATH_HIDDEN_LIB".downcase, "a", "zz_hidden.rb")
