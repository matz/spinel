# Required before entry's class String guards.
class String
  def sp_cross_md_a
    "from_lib1"
  end

  unless method_defined?(:sp_cross_md_chain)
    def sp_cross_md_chain
      "chain_from_lib1"
    end
  end
end
