# A module whose feature hook runs for each of 80 classes the program
# writes, more than the nesting the compiler allows a hook's classes: the
# guard counts nesting depth, not the number of includes.

module Counted
  def self.append_features(base)
    super
    base.class_eval("def counted = :yes")
  end
end

class C0; include Counted; end
class C1; include Counted; end
class C2; include Counted; end
class C3; include Counted; end
class C4; include Counted; end
class C5; include Counted; end
class C6; include Counted; end
class C7; include Counted; end
class C8; include Counted; end
class C9; include Counted; end
class C10; include Counted; end
class C11; include Counted; end
class C12; include Counted; end
class C13; include Counted; end
class C14; include Counted; end
class C15; include Counted; end
class C16; include Counted; end
class C17; include Counted; end
class C18; include Counted; end
class C19; include Counted; end
class C20; include Counted; end
class C21; include Counted; end
class C22; include Counted; end
class C23; include Counted; end
class C24; include Counted; end
class C25; include Counted; end
class C26; include Counted; end
class C27; include Counted; end
class C28; include Counted; end
class C29; include Counted; end
class C30; include Counted; end
class C31; include Counted; end
class C32; include Counted; end
class C33; include Counted; end
class C34; include Counted; end
class C35; include Counted; end
class C36; include Counted; end
class C37; include Counted; end
class C38; include Counted; end
class C39; include Counted; end
class C40; include Counted; end
class C41; include Counted; end
class C42; include Counted; end
class C43; include Counted; end
class C44; include Counted; end
class C45; include Counted; end
class C46; include Counted; end
class C47; include Counted; end
class C48; include Counted; end
class C49; include Counted; end
class C50; include Counted; end
class C51; include Counted; end
class C52; include Counted; end
class C53; include Counted; end
class C54; include Counted; end
class C55; include Counted; end
class C56; include Counted; end
class C57; include Counted; end
class C58; include Counted; end
class C59; include Counted; end
class C60; include Counted; end
class C61; include Counted; end
class C62; include Counted; end
class C63; include Counted; end
class C64; include Counted; end
class C65; include Counted; end
class C66; include Counted; end
class C67; include Counted; end
class C68; include Counted; end
class C69; include Counted; end
class C70; include Counted; end
class C71; include Counted; end
class C72; include Counted; end
class C73; include Counted; end
class C74; include Counted; end
class C75; include Counted; end
class C76; include Counted; end
class C77; include Counted; end
class C78; include Counted; end
class C79; include Counted; end
p C0.new.counted, C40.new.counted, C79.new.counted
