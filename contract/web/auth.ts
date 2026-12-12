// TS mirror of contract/auth.h. Hand-maintained.

export type LoginRequest = {
  username: string;
  password: string;
};

export type RefreshRequest = {
  refresh_token: string;
};

export type AuthTokens = {
  access_token: string;
  refresh_token: string;
  expires_in_seconds: number;
};

export type AuthError = {
  status: number;
  code: string;
  message: string;
};
