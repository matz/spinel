File.write("/tmp/drift_wtn_neg.txt", "hello\n")
begin; p File.read("/tmp/drift_wtn_neg.txt", -1); rescue => e; puts e.class; end
begin; p IO.read("/tmp/drift_wtn_neg.txt", -1); rescue => e; puts e.class; end
