# The program's downcase answers nil, which has no delete: CRuby raises NoMethodError.
class String
  def downcase = nil
end
load File.join(__dir__, "LOAD_PATH_HIDDEN_LIB".downcase.delete("x"), "a", "zz_hidden.rb")
