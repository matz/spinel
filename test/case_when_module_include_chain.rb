# A module label matches a class value through a long or shared include
# chain of the module the class extends.
module M; end
module A0; include M; end
module A1; include A0; end
module A2; include A1; end
module A3; include A2; end
module A4; include A3; end
module A5; include A4; end
module A6; include A5; end
module A7; include A6; end
module A8; include A7; end
module A9; include A8; end
class K; extend A9; end

# Comparable through a module of the program
module CA; include Comparable; end
module CB; include CA; end
class CK; extend CB; end

# two paths to the same module
module D0; include M; end
module DL; include D0; end
module DR; include D0; end
module DT; include DL; include DR; end
class DK; extend DT; end

class Plain; end

p(case K when M then 1 else 2 end)
p(case K when A5 then 1 else 2 end)
p(case CK when Comparable then 1 else 2 end)
p(case DK when M then 1 else 2 end)
p(case DK when D0 then 1 else 2 end)
p(case Plain when M then 1 else 2 end)
p(case Plain when Comparable then 1 else 2 end)
