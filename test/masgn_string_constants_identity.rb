# Multiple assignment from a typed Array[String] into String constants.
masgn_strs = [+"const_a", +"const_b"]
STR_MA_A, STR_MA_B = masgn_strs
STR_MA_A << "!"
p [STR_MA_A, STR_MA_B, masgn_strs]
