# Regression test for > VER_MAX_ARMS (64) version histories in top-level
# private-def live guards (cplan_top_def_live_hist / cplan_top_def_live /
# ver_guard_writes), plus ver_entry_ix unindexed-tail reuse in
# ver_chain_absent_entry.
FLAG = ARGV.length

def helper; 0; end

# 70 uncollapsed aliases under a taken branch: explicit-receiver call must
# report "private method", not "undefined method".
if FLAG == 0
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
  alias top_many_hit helper
end

# 70 uncollapsed aliases under an untaken branch: explicit-receiver call must
# report "undefined method", not "private method".
if FLAG == 1
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
  alias top_many_miss helper
end

begin; Object.new.top_many_hit; rescue NoMethodError => e; puts e.message; end
begin; Object.new.top_many_miss; rescue NoMethodError => e; puts e.message; end

# Two subclasses with conditional method_missing calling super to a late
# ParentMM#method_missing (exercises ver_entry_ix unindexed tail in
# ver_chain_absent_entry during ver_named_asks).
class ParentMM; end
class ChildAMM < ParentMM
  if FLAG == 1
    def method_missing(m, *a); [:a, super]; end
  end
end
class ChildBMM < ParentMM
  if FLAG == 1
    def method_missing(m, *a); [:b, super]; end
  end
end
if FLAG == 0
  begin; ChildAMM.new.zzz; rescue NoMethodError => e; puts e.class; end
  begin; ChildBMM.new.zzz; rescue NoMethodError => e; puts e.class; end
end
class ParentMM
  def method_missing(m, *a); [:parent, m]; end
end
p ChildAMM.new.zzz
p ChildBMM.new.zzz
