# modules that share the modules they mix in: each is asked for a constant once
SEEK_DATA = 0
module Mix0; LOCK_EX = 77; end
module Mix1; include Mix0; include Mix0; include Mix0; include Mix0; end
module Mix2; include Mix1; include Mix1; include Mix1; include Mix1; end
module Mix3; include Mix2; include Mix2; include Mix2; include Mix2; end
module Mix4; include Mix3; include Mix3; include Mix3; include Mix3; end
module Mix5; include Mix4; include Mix4; include Mix4; include Mix4; end
module Mix6; include Mix5; include Mix5; include Mix5; include Mix5; end
module Mix7; include Mix6; include Mix6; include Mix6; include Mix6; end
module Mix8; include Mix7; include Mix7; include Mix7; include Mix7; end
module Mix9; include Mix8; include Mix8; include Mix8; include Mix8; end
module Mix10; include Mix9; include Mix9; include Mix9; include Mix9; end
module Mix11; include Mix10; include Mix10; include Mix10; include Mix10; end
module Mix12; include Mix11; include Mix11; include Mix11; include Mix11; end
module Mix13; include Mix12; include Mix12; include Mix12; include Mix12; end
module Mix14; include Mix13; include Mix13; include Mix13; include Mix13; end
module Mix15; include Mix14; include Mix14; include Mix14; include Mix14; end
module Mix16; include Mix15; include Mix15; include Mix15; include Mix15; end
module Mix17; include Mix16; include Mix16; include Mix16; include Mix16; end
module Mix18; include Mix17; include Mix17; include Mix17; include Mix17; end
module Mix19; include Mix18; include Mix18; include Mix18; include Mix18; end
module Mix20; include Mix19; include Mix19; include Mix19; include Mix19; end
module Mix21; include Mix20; include Mix20; include Mix20; include Mix20; end
module Mix22; include Mix21; include Mix21; include Mix21; include Mix21; end
module Mix23; include Mix22; include Mix22; include Mix22; include Mix22; end
module Mix24; include Mix23; include Mix23; include Mix23; include Mix23; end
File.include(Mix24)
# (a constant Mix0 has, further off than the lookup goes: it may not be walked once a path either)
class File; def self.lock = LOCK_EX; end
File.lock
p SEEK_DATA, File.include?(Mix0)
