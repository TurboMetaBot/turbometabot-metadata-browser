# Lessons Learned — Agent Operational Rules

This document contains permanent operational rules derived from past failures during maintenance and execution tasks. All agents should read this to ensure project documentation integrity and command reliability.

## 1. The "Surgical Update" Rule (for Docs Maintenance)
**Context:** Complex regex replacements on heavily mang/mangled text often lead to recursive duplication or interleaving errors.
**Rule:** When a file is detected as corrupted or structurally unstable, **do not** attempt a eplace with complex patterns. Instead, identify a stable, uncorrupted anchor (e.g., a known header or marker) and perform a **Surgical Overwrite**: truncate the file at the anchor and prepend/append clean, verified content.

## 2. The "Tool Compliance" Rule (for Shell Execution)
**Context:** shell_command failures due to mismatched justification and sandbox_permissions.
**Rule:** Never provide a justification parameter in a shell_command without explicitly setting sandbox_permissions="require_escalated". Failure to do so results in an immediate tool rejection.

## 3. The "Literal Here-String" Rule (for Markdown/Code manipulation)
**Context:** Using double quotes ("...") or standard string interpolation in PowerShell when handling Markdown content causes the parser to misinterpret backticks (`  `) as escape sequences, leading to "Unexpected token" errors.
**Rule:** When performing file updates involving Markdown, code snippets, or text containing backticks, **do not** use interpolated strings. Use **Literal Here-Strings** (@' ... '@) or single-quoted strings to ensure the content is treated as literal text without escape-sequence evaluation.
