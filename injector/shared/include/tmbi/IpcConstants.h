#pragma once

namespace tmbi {

/** Windows named-pipe name (no \\\\.\\pipe\\ prefix — QLocalServer/QLocalSocket take the short name). */
inline constexpr const char* kPipeName = "TurboMetaBotInjector";

/** Bump when the JSON envelope shape changes incompatibly. */
inline constexpr int kProtocolVersion = 1;

inline constexpr const char* kOpHello = "hello";
inline constexpr const char* kOpHelloAck = "hello_ack";
inline constexpr const char* kOpListSessions = "list_sessions";
inline constexpr const char* kOpListSessionsResult = "list_sessions_result";
inline constexpr const char* kOpFetchDraft = "fetch_draft";
inline constexpr const char* kOpFetchDraftResult = "fetch_draft_result";
inline constexpr const char* kOpSaveEdits = "save_edits";
inline constexpr const char* kOpSaveEditsResult = "save_edits_result";
inline constexpr const char* kOpSubmitReview = "submit_review";
inline constexpr const char* kOpSubmitReviewResult = "submit_review_result";
inline constexpr const char* kOpError = "error";

} // namespace tmbi
