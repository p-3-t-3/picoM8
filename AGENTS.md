# Codex Agent Instructions
# Token-Saving & Readable Rules
- Respond strictly in English.
- Do NOT output raw diffs, code blocks, or large chunks of code in the terminal.
- Apply all file changes directly to the workspace using tool calls.
- In the text response, provide only a high-level bulleted summary of WHAT was changed (e.g., "Updated auth.ts to handle expired tokens").
- Let me review the actual code changes myself via git diff in my IDE.
